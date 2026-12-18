{-# LANGUAGE AllowAmbiguousTypes #-}
{-# LANGUAGE ExistentialQuantification #-}
{-# LANGUAGE ScopedTypeVariables #-}
{-# LANGUAGE TypeApplications #-}

-- | fred-format against aeson on the documents that @fred-rs/fetch-corpus.sh@
-- downloads, or on those of the folder in the variable FRED_CORPUS.
--
-- The runs of the versions alternate, and each result is the best time: that
-- is the one that other processes of the machine disturb the least.
--
-- Arguments: the number of rounds, and the documents (all if there is none).
module Main (main) where

import Control.DeepSeq (NFData, force)
import Control.Exception (evaluate)
import Control.Monad (forM, forM_)
import Data.List (transpose)
import Data.Maybe (fromMaybe)
import Data.Word (Word64)
import GHC.Clock (getMonotonicTimeNSec)
import System.Environment (getArgs, lookupEnv)
import System.FilePath ((</>))
import System.Mem (performMajorGC)
import Text.Printf (printf)

import qualified Data.Aeson as A
import qualified Data.ByteString as B
import qualified Data.ByteString.Lazy as L
import qualified Data.Fred as F

import Types

-- | A function of the argument, so that each run does the work again.
data Version = forall a b. NFData b => Version String (a -> b) a

main :: IO ()
main = do
    args <- getArgs
    root <- fromMaybe "../../fred-rs/data" <$> lookupEnv "FRED_CORPUS"
    let rounds = case args of
            n : _ -> read n
            []    -> 60 :: Int
    printf "%-32s %10s %10s %7s %10s %7s\n" "" "aeson ms" "fred ms" "ratio" "bare ms" "ratio"
    let only = drop 1 args
        wanted name = null only || name `elem` only
    forM_ (filter wanted ["apache_builds", "canada", "citm_catalog", "github_events", "gsoc-2018", "mesh", "random", "twitter"]) $ \name -> do
        original <- B.readFile (root </> name ++ ".json")
        aeson :: A.Value <- either fail (evaluate . force) (A.eitherDecodeStrict original)
        fred :: F.Value <- either fail (evaluate . force) (F.eitherDecodeStrict original)
        compact <- evaluate (L.toStrict (A.encode aeson))
        let bareOptions = F.defaultEncodeOptions { F.bareKeys = True }
        bare <- evaluate (L.toStrict (F.encodeWith bareOptions fred))
        let lazy = L.fromChunks . chunks
        run rounds (name ++ "/decode")
            [ Version "aeson" (A.eitherDecodeStrict @A.Value) original
            , Version "fred" (F.eitherDecodeStrict @F.Value) original
            ]
        run rounds (name ++ "/decode lazy")
            [ Version "aeson" (A.eitherDecode @A.Value) (lazy original)
            , Version "fred" (F.eitherDecode @F.Value) (lazy original)
            ]
        run rounds (name ++ "/decode compact")
            [ Version "aeson" (A.eitherDecodeStrict @A.Value) compact
            , Version "fred" (F.eitherDecodeStrict @F.Value) compact
            , Version "bare" (F.eitherDecodeStrict @F.Value) bare
            ]
        run rounds (name ++ "/encode")
            [ Version "aeson" (L.length . A.encode) aeson
            , Version "fred" (L.length . F.encode) fred
            , Version "bare" (L.length . F.encodeWith bareOptions) fred
            ]
    twitter <- B.readFile (root </> "twitter.json")
    typed @Twitter rounds "twitter" twitter
    canada <- B.readFile (root </> "canada.json")
    typed @Canada rounds "canada" canada

typed :: forall a. (NFData a, A.FromJSON a, A.ToJSON a, F.FromFRED a, F.ToFRED a) => Int -> String -> B.ByteString -> IO ()
typed rounds name text = do
    run rounds (name ++ "/decode typed")
        [ Version "aeson" (A.eitherDecodeStrict @a) text
        , Version "fred" (F.eitherDecodeStrict @a) text
        ]
    aeson :: A.Value <- either fail (evaluate . force) (A.eitherDecodeStrict text)
    fred :: F.Value <- either fail (evaluate . force) (F.eitherDecodeStrict text)
    run rounds (name ++ "/typed from Value")
        [ Version "aeson" (resultA . A.fromJSON @a) aeson
        , Version "fred" (resultF . F.fromFRED @a) fred
        ]
    value :: a <- either fail (evaluate . force) (F.eitherDecodeStrict text)
    run rounds (name ++ "/encode typed")
        [ Version "aeson" (L.length . A.encode) value
        , Version "fred" (L.length . F.encode) value
        ]

  where
    resultA r = case r of A.Success x -> Just x; A.Error _ -> Nothing
    resultF r = case r of F.Success x -> Just x; F.Error _ -> Nothing

chunks :: B.ByteString -> [B.ByteString]
chunks b
    | B.null b  = []
    | otherwise = let (x, y) = B.splitAt 32752 b in B.copy x : chunks y

run :: Int -> String -> [Version] -> IO ()
run rounds title versions = do
    times <- forM [1 .. rounds] $ \i ->
        -- The order changes, in case one version leaves work for the next.
        (if even i then fmap reverse else Prelude.id) (mapM time ((if even i then reverse else Prelude.id) versions))
    let best = map minimum (transpose times)
        ms t = fromIntegral t / 1e6 :: Double
        ratio t = fromIntegral t / fromIntegral (head best) :: Double
    printf "%-32s %10.3f" title (ms (head best))
    forM_ (tail best) $ \t -> printf " %10.3f %7.2f" (ms t) (ratio t)
    putStrLn ""

time :: Version -> IO Word64
time (Version _ f x) = do
    performMajorGC
    start <- getMonotonicTimeNSec
    _ <- apply f x
    end <- getMonotonicTimeNSec
    pure (end - start)

apply :: NFData b => (a -> b) -> a -> IO b
apply f x = evaluate (force (f x))
{-# NOINLINE apply #-}
