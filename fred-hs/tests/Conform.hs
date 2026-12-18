{-# LANGUAGE OverloadedStrings #-}

-- | A filter for the test @differential.py@: @fred-tests conform@.
--
-- Each input line is a FRED document as a JSON string. Each output line is a
-- JSON object with an @error@, or with
--
-- * @value@: the value in the representation of the shared suite
-- * @texts@: the value written back in several ways
--
-- The line is a JSON string with a message instead if the ways to read or to
-- write the document do not agree.
module Conform (main) where

import Data.Either (isLeft)
import Data.Fred
import Data.Text (Text)
import System.IO (hFlush, isEOF, stdout)

import qualified Data.ByteString as B
import qualified Data.ByteString.Char8 as B8
import qualified Data.ByteString.Lazy as L
import qualified Data.ByteString.Lazy.Char8 as L8
import qualified Data.Fred.Text as FT
import qualified Data.Text as T
import qualified Data.Text.Encoding as TE
import qualified Data.Text.Lazy as TL

import Envelope

main :: IO ()
main = do
    end <- isEOF
    if end then pure () else do
        line <- B8.getLine
        text <- either fail pure (eitherDecodeStrict line)
        L8.putStrLn (encode (conform (TE.encodeUtf8 text)))
        hFlush stdout
        main

conform :: B.ByteString -> Value
conform document = case results of
    Left e : rest
        | all isLeft rest -> object ["error" .= e]
    Right v : rest
        | all (== Right v) rest -> if all ((== Right v) . eitherDecodeStrict . TE.encodeUtf8) (texts v)
            then object ["value" .= toEnvelope v, "texts" .= texts v]
            else String (T.pack ("not read back: " ++ show (texts v)))
    _ -> String (T.pack ("the ways to read disagree: " ++ show results))
  where
    results = [decoder document | (_, decoder) <- inputs] :: [Either String Value]

texts :: Value -> [Text]
texts v =
    [ utf8 (encode v)
    , utf8 (encodeWith defaultEncodeOptions { bareKeys = True } v)
    , TL.toStrict (FT.encodeToLazyText v)
    ]
  where
    utf8 = TE.decodeUtf8 . L.toStrict
