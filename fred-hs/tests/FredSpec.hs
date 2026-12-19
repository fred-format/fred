{-# LANGUAGE AllowAmbiguousTypes #-}
{-# LANGUAGE OverloadedStrings #-}
{-# LANGUAGE QuasiQuotes #-}
{-# LANGUAGE ScopedTypeVariables #-}
{-# LANGUAGE TypeApplications #-}

-- | What FRED adds to JSON, through the public functions.
module FredSpec (tests) where

import Control.Exception (ErrorCall, evaluate, try)
import Data.Either (isLeft)
import Data.Fixed (Fixed (..))
import Data.Fred
import Data.Fred.Encoding (encodingToLazyByteString, unsafeToEncoding)
import Data.Fred.QQ.Simple (fredQQ)
import Data.Fred.Types (Parser, parseEither, parseMaybe)
import Data.Int (Int8)
import Data.List (isInfixOf)
import Data.Map (Map)
import Data.Text (Text)
import Data.Time
import Data.Word (Word8)
import Numeric.Natural (Natural)
import Test.Tasty (TestTree, testGroup)
import Test.Tasty.HUnit
import Test.Tasty.QuickCheck (Arbitrary, Property, counterexample, testProperty, (.&&.), (===), (==>))

import qualified Data.ByteString as B
import qualified Data.ByteString.Builder as BB
import qualified Data.ByteString.Lazy as L
import qualified Data.ByteString.Short as SB
import qualified Data.Fred.Encoding as E
import qualified Data.Fred.Key as K
import qualified Data.Fred.KeyMap as KM
import qualified Data.Fred.Text as FT
import qualified Data.Map as M
import qualified Data.Text as T
import qualified Data.Text.Encoding as TE
import qualified Data.Text.Lazy as TL
import qualified Data.Text.Lazy.Encoding as TLE

import Envelope
import Instances ()

tests :: TestTree
tests = testGroup "FRED" [valueTests, tagTests, timeTests, byteTests, numberTests, keyTests, encoderTests, propertyTests]

value :: L.ByteString -> Either String Value
value = eitherDecode

-- | The document decodes to the value, which is written as the second text.
same :: (Eq a, Show a, FromFRED a, ToFRED a) => L.ByteString -> a -> L.ByteString -> TestTree
same text x written = testCase (show text) $ do
    eitherDecode text @?= Right x
    encode x @?= written
    encode (toFRED x) @?= written

rejects :: forall a. (Show a, FromFRED a) => L.ByteString -> String -> TestTree
rejects text part = testCase ("not " ++ show text) $ case eitherDecode text :: Either String a of
    Left e  -> part `isInfixOf` e @? ("wrong message: " ++ e)
    Right x -> assertFailure (show x)

valueTests :: TestTree
valueTests = testGroup "Value"
    [ same "{a: 1, a: 2}" (object ["a" .= (2 :: Int)]) "{\"a\":2}"
    , same "{a: 1, b: 2} * a: 3" (object ["a" .= (3 :: Int), "b" .= (2 :: Int)]) "{\"a\":3,\"b\":2}"
    , same "[1] * 2 * [3]" [Number 1, Number 2, toFRED [3 :: Int]] "[1,2,[3]]"
    , same "`a\\b`" (String "a\\b") "\"a\\\\b\""
    , same "// c\n[1 2 // d\n 3,]" [1, 2, 3 :: Int] "[1,2,3]"
    , testCase "quasiquoter" $
        [fredQQ| // a comment
            {a: 2026-12-18, b: Some (k = nan) #"aGk", c: .None} |]
            @?= object
                [ "a" .= Temporal (Date (fromGregorian 2026 12 18))
                , "b" .= Tag "Some" (KM.singleton "k" (NonFinite NaN)) (Bytes "hi")
                , "c" .= Tag "None" KM.empty Null
                ]
    , testCase "embedded document" $
        parseMaybe (withEmbeddedFRED "x" parseFRED) (String "[1 2]") @?= Just [1, 2 :: Int]
    , testCase "file" $ decodeFileStrict "no such file" `failsIO` "no such file"
    ]
  where
    failsIO :: IO (Maybe Value) -> String -> Assertion
    failsIO action part = try action >>= \r -> case r of
        Left (e :: IOError) -> part `isInfixOf` show e @? show e
        Right _             -> assertFailure "no error"

tagTests :: TestTree
tagTests = testGroup "tags"
    [ same "Some (a=1 b=2) 3" (Tag "Some" (KM.fromList [("a", Number 1), ("b", Number 2)]) (Number 3)) "Some (\"a\"=1,\"b\"=2) 3"
    , same ".None" (Tag "None" KM.empty Null) ".None"
    , same "None null" (Tag "None" KM.empty Null) ".None"
    , same ".None (a=1)" (Tag "None" (KM.singleton "a" (Number 1)) Null) ".None (\"a\"=1)"
    , same "a () b c 1" (Tag "a" KM.empty (Tag "b" KM.empty (Tag "c" KM.empty (Number 1)))) "a b c 1"
    , same "@ref \"/a\"" (Tag "@ref" KM.empty (String "/a")) "@ref \"/a\""
    , testGroup "a typed value ignores the tags"
        [ ignores "1" (1 :: Int)
        , ignores "1.5" (1.5 :: Double)
        , ignores "\"a\"" ("a" :: Text)
        , ignores "\"a\"" ("a" :: String)
        , ignores "\"a\"" 'a'
        , ignores "true" True
        , ignores "null" ()
        , ignores "[1, x 2]" [1, 2 :: Int]
        , ignores "[1, x true]" (1 :: Int, True)
        , ignores "{a: x 1}" (M.singleton "a" 1 :: Map Text Int)
        , ignores "{a: 1}" (KM.singleton "a" (1 :: Int))
        , ignores "[[[1], x 2]]" (M.singleton [1] 2 :: Map [Int] Int)
        , ignores "{Left: x 1}" (Left 1 :: Either Int Int)
        , ignores "1" (Just (1 :: Int))
        , ignores "2026-12-18" (fromGregorian 2026 12 18)
        , ignores "#\"aGk\"" ("hi" :: B.ByteString)
        , ignores "\"monday\"" Monday
        , ignores "\"2026-12\"" (read "2026-12" :: YearMonth')
        , ignores "{numerator: 1, denominator: x 2}" (0.5 :: Rational)
        ]
    , testGroup "Maybe"
        [ testCase (show text) $ eitherDecode text @?= Right (Nothing :: Maybe Int)
        | text <- ["null", ".None", ".none", ".Nothing", "None (a=1) null", "a .None"] ]
    -- Regression (fred-hs, 2026-12-18): a misspelled constructor was Nothing.
    , rejects @(Maybe Int) ".Nome" "Int"
    , rejects @(Maybe Ordering) ".Lt" "Ordering"
    , testCase "Maybe keeps the tag of a Value" $
        decode "[x 1, .y]" @?= Just [Just (Tag "x" KM.empty (Number 1)), Just (Tag "y" KM.empty Null)]
    , testGroup "withTag"
        [ testCase "reads the name, the metadata and the value" $
            (value "Circle (unit = \"cm\") {radius: 2}" >>= parseEither circle) @?= Right (2, "cm")
        , testCase "an error in the value" $
            (value "Circle (unit = \"cm\") {}" >>= parseEither circle) @?= Left "Error in $: key \"radius\" not found"
        , testCase "no tag" $
            (value "[1]" >>= parseEither circle) @?= Left "Error in $: parsing Shape failed, expected Tag, but encountered Array"
        , testCase "withObject and others ignore tags" $ do
            (value "a b {x: c 1}" >>= parseEither (withObject "o" (.: "x"))) @?= Right (1 :: Int)
            (value "a [1]" >>= parseEither (withArray "o" (pure . length))) @?= Right 1
            (value "a \"b\"" >>= parseEither (withText "o" pure)) @?= Right "b"
            (value "a true" >>= parseEither (withBool "o" pure)) @?= Right True
            (value "a 1" >>= parseEither (withScientific "o" pure)) @?= Right 1
            (value "a #\"aGk\"" >>= parseEither (withBytes "o" pure)) @?= Right "hi"
        , testCase "untag" $ (untag <$> value "a (b=1) c 2") @?= Right (Number 2)
        ]
    , testCase "isTagName" $ do
        map isTagName ["a", "@ref", "x-1", "caf\233", "info", "a."] @?= replicate 6 True
        map isTagName ["", "a b", "null", "true", "inf", "nan", "1a", "-a", ".a", "a:", "#x", "\160"] @?= replicate 12 False
    , testCase "encoding a name that is not an identifier is an error" $ do
        r <- try (evaluate (L.length (encode (Tag "a b" KM.empty Null))))
        case r of
            Left (_ :: ErrorCall) -> pure ()
            Right _               -> assertFailure "no error"
    ]
  where
    circle :: Value -> Parser (Double, Text)
    circle = withTag "Shape" $ \name meta v -> case name of
        "Circle" -> (,) <$> withObject "Circle" (.: "radius") v <*> meta .: "unit"
        _        -> fail "unknown shape"
    ignores text x = testCase (show text) $ do
        eitherDecode text @?= Right x
        eitherDecode ("t (a=1) u " <> text) @?= Right x

-- | 'Data.Time.Calendar.Month.Month', through its text.
newtype YearMonth' = YearMonth' String
  deriving (Eq, Show)

instance Read YearMonth' where
    readsPrec _ s = [(YearMonth' s, "")]

instance FromFRED YearMonth' where
    parseFRED = withText "Month" (pure . YearMonth' . T.unpack)

timeTests :: TestTree
timeTests = testGroup "dates and times"
    [ same "2026-12-18" day "2026-12-18"
    , same "12:30:00" noon "12:30:00"
    , same "12:30:00.500" (TimeOfDay 12 30 0.5) "12:30:00.5"
    , same "12:30:60" (TimeOfDay 12 30 60) "12:30:60"
    , same "12:30:00.123456789012" (TimeOfDay 12 30 (MkFixed 123456789012)) "12:30:00.123456789012"
    , same "12:30:00.12345678901200" (TimeOfDay 12 30 (MkFixed 123456789012)) "12:30:00.123456789012"
    , same "2026-12-18T12:30:00" (LocalTime day noon) "2026-12-18T12:30:00"
    , same "2026-12-18t12:30:00-03:00" (ZonedTime (LocalTime day noon) (minutesToTimeZone (-180))) "2026-12-18T12:30:00-03:00"
    , same "2026-12-18T12:30:00z" (ZonedTime (LocalTime day noon) utc) "2026-12-18T12:30:00Z"
    , same "2026-12-18T12:30:00Z" (UTCTime day 45000) "2026-12-18T12:30:00Z"
    , testCase "UTCTime from any offset" $ decode "2026-12-18T22:30:00-03:30" @?= Just (UTCTime (succ day) 7200)
    , testCase "leap second" $ do
        decode "1990-12-31T23:59:60Z" @?= Just (UTCTime (fromGregorian 1990 12 31) 86400)
        decode "1990-12-31T15:59:60.5-08:00" @?= Just (UTCTime (fromGregorian 1990 12 31) 86400.5)
        encode (UTCTime (fromGregorian 1990 12 31) 86400.5) @?= "1990-12-31T23:59:60.5Z"
        assertBool "only at the end of a day in UTC" (isLeft (eitherDecode "1990-12-31T12:00:60Z" :: Either String UTCTime))
    , testGroup "a value does not change to fit the type"
        [ rejects @Value "12:30:00.1234567890123" "12"
        , rejects @TimeOfDay "12:30:00.1234567890123" "12"
        , rejects @Day "2026-12-18T12:30:00" "Day"
        , rejects @Day "12:30:00" "Day"
        , rejects @TimeOfDay "2026-12-18T12:30:00" "TimeOfDay"
        , rejects @LocalTime "2026-12-18T12:30:00Z" "LocalTime"
        , rejects @LocalTime "2026-12-18" "LocalTime"
        , rejects @UTCTime "2026-12-18T12:30:00" "UTCTime"
        , rejects @ZonedTime "2026-12-18T12:30:00" "ZonedTime"
        , rejects @Text "2026-12-18" "String"
        , rejects @Int "2026-12-18" "Int"
        ]
    , testGroup "the strings of aeson are read"
        [ testCase "Day" $ decode "\"2026-12-18\"" @?= Just day
        , testCase "TimeOfDay" $ decode "\"12:30\"" @?= Just noon
        , testCase "LocalTime" $ decode "\"2026-12-18 12:30\"" @?= Just (LocalTime day noon)
        , testCase "UTCTime" $ decode "\"2026-12-18T12:30:00Z\"" @?= Just (UTCTime day 45000)
        , testCase "ZonedTime" $ decode "\"2026-12-18T12:30:00-03:00\"" @?= Just (ZonedTime (LocalTime day noon) (minutesToTimeZone (-180)))
        ]
    , testGroup "values without a literal are strings"
        [ same "\"10000-01-01\"" (fromGregorian 10000 1 1) "\"10000-01-01\""
        , same "\"-0001-01-01\"" (fromGregorian (-1) 1 1) "\"-0001-01-01\""
        , same "\"10000-01-01T12:30:00\"" (LocalTime (fromGregorian 10000 1 1) noon) "\"10000-01-01T12:30:00\""
        , testCase "in a Value" $ encode (Temporal (Date (fromGregorian 10000 1 1))) @?= "\"10000-01-01\""
        ]
    , same "{\"2026-12-18\": 1}" (M.singleton day 1 :: Map Day Int) "{\"2026-12-18\":1}"
    , testCase "equality of date-times" $ do
        let at h o = Temporal (OffsetDateTime (ZonedTime (LocalTime day (TimeOfDay h 0 0)) (minutesToTimeZone o)))
        assertBool "the same instant with another offset" (at 12 0 /= at 13 60)
        at 12 0 @?= Temporal (OffsetDateTime (ZonedTime (LocalTime day (TimeOfDay 12 0 0)) (TimeZone 0 True "X")))
    ]
  where
    day = fromGregorian 2026 12 18
    noon = TimeOfDay 12 30 0

byteTests :: TestTree
byteTests = testGroup "bytes"
    [ same "#\"aGk\"" ("hi" :: B.ByteString) "#\"aGk=\""
    , same "#\"aG\nk =\"" ("hi" :: L.ByteString) "#\"aGk=\""
    , same "#\"\"" (SB.pack []) "#\"\""
    , same "#\"//+/\"" (B.pack [0xff, 0xff, 0xbf]) "#\"//+/\""
    , rejects @B.ByteString "\"hi\"" "expected Bytes, but encountered String"
    , rejects @Text "#\"aGk\"" "expected String, but encountered Bytes"
    ]

numberTests :: TestTree
numberTests = testGroup "numbers"
    [ same "0xff_ff" (65535 :: Int) "65535"
    , same "0o17" (15 :: Word8) "15"
    , same "0b1_01" (5 :: Natural) "5"
    , same "1_000.5" (1000.5 :: Double) "1000.5"
    , same "1_0e2" (1000 :: Integer) "1000"
    , testCase "everywhere an integer is" $ do
        decode "[0x10, 1_0]" @?= Just (16 :: Integer, 10 :: Double)
        decode "{\"1\": 0x10}" @?= Just (M.singleton (1 :: Int) (16 :: Int))
    , rejects @Int8 "0x80" "Int8"
    , rejects @Int "inf" "expected Number, but encountered"
    , rejects @Integer "nan" "expected Number, but encountered"
    , rejects @Int "1.5" "Int"
    , same "[inf, -inf]" [1 / 0, -1 / 0 :: Double] "[inf,-inf]"
    , same "[inf, -inf, nan]" [NonFinite PosInfinity, NonFinite NegInfinity, NonFinite NaN] "[inf,-inf,nan]"
    , testCase "nan" $ do
        fmap isNaN (decode "nan" :: Maybe Double) @?= Just True
        encode (0 / 0 :: Double) @?= "nan"
        encode (0 / 0 :: Float) @?= "nan"
    , same "{\"+inf\": 1}" (M.singleton (1 / 0) 1 :: Map Double Int) "{\"+inf\":1}"
    ]

keyTests :: TestTree
keyTests = testGroup "bare keys"
    [ testCase "identifiers only" $
        bare (M.fromList [(k, 1 :: Int) | k <- ["a" :: Text, "a b", "", "null", "true", "inf", "-inf", "1", "x1", "@a", "caf\233", "a\"b", "a\\", "\160"]])
            @?= toUtf8 "{\"\":1,\"-inf\":1,\"1\":1,@a:1,a:1,\"a b\":1,\"a\\\"b\":1,\"a\\\\\":1,caf\233:1,inf:1,null:1,true:1,x1:1,\"\160\":1}"
    , testCase "strings stay" $ bare ["a" :: Text, "a:", "\":", "//", "`", "\\\""] @?= "[\"a\",\"a:\",\"\\\":\",\"//\",\"`\",\"\\\\\\\"\"]"
    , testCase "metadata" $ bare (Tag "t" (KM.singleton "k" (object ["a" .= String "b"])) (object ["c" .= String "d"])) @?= "t (k={a:\"b\"}) {c:\"d\"}"
    , testCase "numbers keep their form" $ bare (M.singleton ("a" :: Text) (1 :: Double)) @?= "{a:1.0}"
    , testCase "comments and raw strings of unsafeToEncoding" $
        bare (Raw "{\"a\": ``\"b\":`\"c\":`` // \"d\":\n \"e\":1}") @?= "{a: ``\"b\":`\"c\":`` // \"d\":\n e:1}"
    , testCase "bytes" $ bare (M.singleton ("a" :: Text) ("hi" :: B.ByteString)) @?= "{a:#\"aGk=\"}"
    ]
  where
    bare :: ToFRED a => a -> L.ByteString
    bare = encodeWith defaultEncodeOptions { bareKeys = True }
    toUtf8 = L.fromStrict . TE.encodeUtf8

newtype Raw = Raw B.ByteString

instance ToFRED Raw where
    toFRED _ = Null
    toEncoding (Raw b) = unsafeToEncoding (BB.byteString b)

encoderTests :: TestTree
encoderTests = testGroup "encoder"
    [ testCase "tags" $ do
        out (E.tag "a" (E.int 1)) @?= "a 1"
        out (E.nullaryTag "a") @?= ".a"
        out (E.tagWith "a" ("k" .= (1 :: Int) <> "l" .= True) (E.int 1)) @?= "a (\"k\"=1,\"l\"=true) 1"
        out (E.tagWith "a" mempty (E.int 1)) @?= "a 1"
        out (E.bytes "hi") @?= "#\"aGk=\""
    , testCase "plain data is JSON" $
        encode (object ["a" .= [Null, Bool True, Number 1.5, String "x"]]) @?= "{\"a\":[null,true,1.5,\"x\"]}"
    ]
  where
    out = encodingToLazyByteString

propertyTests :: TestTree
propertyTests = testGroup "properties"
    [ testProperty "all ways to write and read agree" $ \(v :: Value) ->
        let text = encode v
            strict = L.toStrict text
        in counterexample (show text) $
            ([f strict | (_, f) <- inputs] === replicate 4 (Right v))
            .&&. (eitherDecode (encodeWith defaultEncodeOptions { bareKeys = True } v) === Right v)
            .&&. (TLE.encodeUtf8 (FT.encodeToLazyText v) === text)
    , testProperty "metadata and appends" $ \(v :: Value) w ->
        let append = "[" <> encode v <> "]\n* " <> encode w
        in eitherDecode append === Right [v, w]
    , testProperty "bare keys are the keys that are identifiers" $ \(k :: Text) ->
        let o = KM.singleton (K.fromText k) True
            text = encodeWith defaultEncodeOptions { bareKeys = True } o
        in counterexample (show text) (eitherDecode text === Right o)
    , testProperty "isTagName agrees with the decoder" $ \(t :: Text) -> not (T.null t) ==>
        isTagName t === (eitherDecode (TLE.encodeUtf8 ("." <> TL.fromStrict t)) == Right (Tag t KM.empty Null))
    , testProperty "ByteString" $ both @B.ByteString
    , testProperty "Day" $ both @Day
    , testProperty "TimeOfDay" $ both @TimeOfDay
    , testProperty "LocalTime" $ both @LocalTime
    , testProperty "ZonedTime" $ both @ZonedTime
    , testProperty "UTCTime" $ both @UTCTime
    , testProperty "Temporal" $ \t -> eitherDecode (encode (Temporal t)) === Right (Temporal t)
    ]

both :: (Arbitrary a, Eq a, Show a, FromFRED a, ToFRED a) => a -> Property
both x = (eitherDecode (encode x) === Right x) .&&. (eitherDecode (encode (toFRED x)) === Right x)
