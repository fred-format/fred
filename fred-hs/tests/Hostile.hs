{-# LANGUAGE OverloadedStrings #-}
{-# LANGUAGE ScopedTypeVariables #-}

-- | Documents made to take too much time or memory. Each case has a limit of
-- time far above what it needs, and far below what a quadratic algorithm takes.
module Hostile (tests) where

import Control.DeepSeq (NFData, force)
import Control.Exception (evaluate)
import Data.Fred
import Data.Fred.Types (parseMaybe)
import Data.Hashable (hash)
import Data.Int (Int64)
import Data.Map (Map)
import Data.Scientific (Scientific)
import Data.Text (Text)
import Data.Time (TimeOfDay)
import Numeric.Natural (Natural)
import Test.Tasty (TestTree, localOption, mkTimeout, testGroup)
import Test.Tasty.HUnit

import qualified Data.ByteString as B
import qualified Data.ByteString.Char8 as B8
import qualified Data.ByteString.Lazy as L
import qualified Data.Fred.KeyMap as KM
import qualified Data.Fred.Text as FT
import qualified Data.Text.Lazy as TL
import qualified Data.Vector as V

import Envelope (chunksOf)

tests :: TestTree
tests = localOption (mkTimeout 20000000) $ testGroup "hostile input"
    [ testGroup "nesting"
        [ nested "arrays" "[" "1" "]"
        , nested "objects" "{a:" "1" "}"
        , nested "tags" "a " "1" ""
        , nested "metadata" "a (b=" "1" ") 1"
        , nested "nullary metadata" ".a (b=" "1" ")"
        , testCase "tags of a typed value" $ decodes (B8.concat [times 1000000 "a ", "1"]) (1 :: Int)
        , testCase "Maybe of tags" $ decodes (B8.concat [times 1000000 "a ", ".None"]) (Nothing :: Maybe Int)
        , fails "arrays without an end" (times 1000000 "[")
        , fails "objects without an end" (times 1000000 "{a:")
        , fails "tags without a value" (times 1000000 "a ")
        , fails "metadata without an end" (times 1000000 "a (b=")
        ]
    , testGroup "appends"
        [ testCase "to an array" $ do
            v <- value ("[]" <> times 1000000 "\n* 1")
            case v of
                Array xs -> V.length xs @?= 1000000
                _        -> assertFailure "not an array"
        , testCase "to one key" $ do
            v <- value (B8.concat ("{}" : ["\n* k: " <> B8.pack (show i) | i <- [1 .. 1000000 :: Int]]))
            v @?= object ["k" .= (1000000 :: Int)]
        , testCase "to many keys" $ do
            v <- value (B8.concat ("{}" : ["\n* k" <> B8.pack (show i) <> ": 1" | i <- [1 .. 300000 :: Int]]))
            case v of
                Object o -> KM.size o @?= 300000
                _        -> assertFailure "not an object"
        , testCase "one key repeated in an object" $ do
            v <- value ("{" <> times 1000000 "k: 1," <> "k: 2}")
            v @?= object ["k" .= (2 :: Int)]
        ]
    , testGroup "numbers"
        [ testCase "decimal integer of 4 MB" $ do
            n <- typed (times 4000000 "7") :: IO Integer
            n `mod` 1000 @?= 777
        , testCase "hexadecimal integer of 4 MB" $ do
            n <- typed ("0x" <> times 4000000 "f") :: IO Integer
            assertBool "value" (n == 16 ^ (4000000 :: Int) - 1)
        , testCase "octal and binary integers of 4 MB" $ do
            n <- typed ("0o" <> times 4000000 "7") :: IO Integer
            assertBool "octal" (n == 8 ^ (4000000 :: Int) - 1)
            m <- typed ("0b" <> times 4000000 "1") :: IO Integer
            assertBool "binary" (m == 2 ^ (4000000 :: Int) - 1)
        , testCase "separators in 4 MB" $ do
            n <- typed ("7" <> times 2000000 "_7") :: IO Integer
            n `mod` 1000 @?= 777
        , testCase "fraction of 4 MB" $ do
            x <- typed ("0." <> times 4000000 "3") :: IO Double
            x @?= 1 / 3
        , testCase "1 and 4 million zeros" $ do
            let text = "1" <> times 4000000 "0"
            v <- value text
            v' <- value text
            assertBool "==" (v == v')
            hash v @?= hash v'
            _ <- evaluate (force (parseMaybe parseFRED v :: Maybe Double))
            fails' (Nothing :: Maybe Int) text
        , testGroup "1e1000000000"
            [ testCase "Value" $ do
                v <- value huge
                v' <- value huge
                assertBool "==" (v == v')
                assertBool "/=" (v /= Number 1)
                _ <- evaluate (hash v)
                encode v @?= "1.0e1000000000"
                _ <- evaluate (length (show v))
                pure ()
            , testCase "Double" $ decodes huge (1 / 0 :: Double)
            , testCase "Scientific" $ () <$ (typed huge :: IO Scientific)
            , testCase "small Double" $ decodes "1e-1000000000" (0 :: Double)
            , testCase "Integer" $ fails' (Nothing :: Maybe Integer) huge
            , testCase "Natural" $ fails' (Nothing :: Maybe Natural) huge
            , testCase "Int" $ fails' (Nothing :: Maybe Int) huge
            , testCase "Int64" $ fails' (Nothing :: Maybe Int64) huge
            , testCase "Rational" $ fails' (Nothing :: Maybe Rational) huge
            , testCase "key of a map" $ fails' (Nothing :: Maybe (Map Integer Int)) "{\"1e1000000000\": 1}"
            ]
        , testCase "fraction of a second of 4 MB" $ do
            _ <- typed ("12:00:00.5" <> times 4000000 "0") :: IO TimeOfDay
            fails' (Nothing :: Maybe Value) ("12:00:00." <> times 4000000 "3")
        ]
    , testGroup "text"
        [ testCase "raw string with a fence of a million" $ do
            let fence = times 1000000 "`"
            decodes (fence <> "a" <> fence) ("a" :: Text)
            fails' (Nothing :: Maybe Value) (fence <> "a" <> B8.drop 1 fence)
            fails' (Nothing :: Maybe Value) fence
        , testCase "raw string with runs of every length" $ do
            let runs = B8.concat [B8.replicate n '`' <> "a" | n <- [1 .. 2000]]
            fails' (Nothing :: Maybe Value) (B8.replicate 3000 '`' <> runs)
        , testCase "raw string of a million lines" $ do
            t <- typed ("```\n" <> times 1000000 "  x\n" <> "  ```") :: IO Text
            assertBool "lines" (t == mconcat ("x" : replicate 999999 "\nx"))
        , testCase "bytes of 8 MB with spaces" $ do
            b <- typed ("#\"" <> times 2000000 "aG k " <> "\"") :: IO B.ByteString
            B.length b @?= 4500000
        , testCase "a million comments" $ decodes (times 1000000 "// c\n" <> "1") (1 :: Int)
        , testCase "bare keys" $ do
            let v = object ["a" .= replicate 1000000 ("\"`//" :: Text)]
            L.length (encodeWith defaultEncodeOptions { bareKeys = True } v) @?= L.length (encode v) - 2
        , testCase "tokens of 1 MB in small chunks" $ do
            let a = times 1000000
            mapM_ chunked
                [ a "7", "0x" <> a "f", "0." <> a "3", a "x" <> " 1", "." <> a "x"
                , "{" <> a "x" <> ":1}", "\"" <> a "x" <> "\"", "`" <> a "x" <> "`"
                , "```\n" <> a "x\n" <> "```", "``" <> a "x`" <> "x``", a "`" <> "x" <> a "`"
                , "#\"" <> a "aGk=" <> "\"", "#\"" <> a "aGka" <> "\"", "12:00:00." <> a "0"
                , "//" <> a "x" <> "\n1", a " " <> "1", "[" <> a "1 " <> "]"
                ]
        , testCase "encoding to text" $ TL.length (FT.encodeToLazyText (replicate 1000000 True)) @?= 5000001
        ]
    ]
  where
    huge = "1e1000000000"

times :: Int -> B.ByteString -> B.ByteString
times n = B8.concat . replicate n

-- | The chunks do not change the result.
chunked :: B.ByteString -> Assertion
chunked text = do
    let want = eitherDecodeStrict text :: Either String Value
        got = eitherDecode (chunksOf 1 text)
    assertBool (show (B.take 20 text)) (either (const Nothing) Just want == either (const Nothing) Just got)

typed :: (FromFRED a, NFData a) => B.ByteString -> IO a
typed text = either assertFailure (evaluate . force) (eitherDecodeStrict text)

value :: B.ByteString -> IO Value
value = typed

decodes :: (FromFRED a, NFData a, Eq a, Show a) => B.ByteString -> a -> Assertion
decodes text want = typed text >>= (@?= want)

fails :: String -> B.ByteString -> TestTree
fails name text = testCase name (fails' (Nothing :: Maybe Value) text)

-- | The document is an error for the type of the first argument.
fails' :: forall a. FromFRED a => Maybe a -> B.ByteString -> Assertion
fails' _ text = do
    check (eitherDecodeStrict text)
    check (eitherDecode (L.fromStrict text))
  where
    check :: Either String a -> Assertion
    check r = case r of
        Left e  -> assertBool "the message is too long" (length (take 2000 e) < 2000)
        Right _ -> assertFailure "no error"

-- | A million levels are read, forced, compared, hashed and written back.
nested :: String -> B.ByteString -> B.ByteString -> B.ByteString -> TestTree
nested name open inner close = testCase name $ do
    let text = B.concat [times 1000000 open, inner, times 1000000 close]
    v <- value text
    v' <- either assertFailure (evaluate . force) (eitherDecode (L.fromStrict text))
    assertBool "strict and lazy" (v == v')
    hash v @?= hash v'
    w <- either assertFailure (evaluate . force) (eitherDecode (encode v))
    assertBool "round trip" (v == w)
