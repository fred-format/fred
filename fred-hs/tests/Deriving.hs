{-# LANGUAGE DeriveGeneric #-}
{-# LANGUAGE DerivingStrategies #-}
{-# LANGUAGE OverloadedStrings #-}
{-# LANGUAGE TemplateHaskell #-}

-- | The instances of sum types with 'TaggedValue', with Template Haskell and
-- with "GHC.Generics".
module Deriving (tests) where

import Control.Exception (ErrorCall (..), evaluate, try)
import Data.Char (toLower)
import Data.Fred
import Data.Fred.Encoding (encodingToLazyByteString)
import Data.Fred.TH
import Data.Fred.Types (Parser, parseEither, parse)
import Data.List (isInfixOf)
import GHC.Generics (Generic)
import Test.Tasty (TestTree, testGroup)
import Test.Tasty.HUnit
import Test.Tasty.QuickCheck (Property, counterexample, testProperty, (===))

import qualified Data.ByteString.Lazy as L
import qualified Data.Fred.KeyMap as KM

import Instances ()
import Options
import PropUtils
import Types (Nullary (..), SomeType (..))

-- The instances of these types come from the module Instances, with other options.

thNullaryToFRED :: Nullary -> Value
thNullaryToFRED = $(mkToFRED optsTaggedValue ''Nullary)

thNullaryToEncoding :: Nullary -> Encoding
thNullaryToEncoding = $(mkToEncoding optsTaggedValue ''Nullary)

thNullaryParseFRED :: Value -> Parser Nullary
thNullaryParseFRED = $(mkParseFRED optsTaggedValue ''Nullary)

thEnumParseFRED :: Value -> Parser Nullary
thEnumParseFRED = $(mkParseFRED optsDefault ''Nullary)

gEnumParseFRED :: Value -> Parser Nullary
gEnumParseFRED = genericParseFRED optsDefault

thSomeToFRED :: SomeType Int -> Value
thSomeToFRED = $(mkToFRED optsTaggedValue ''SomeType)

thSomeToEncoding :: SomeType Int -> Encoding
thSomeToEncoding = $(mkToEncoding optsTaggedValue ''SomeType)

thSomeParseFRED :: Value -> Parser (SomeType Int)
thSomeParseFRED = $(mkParseFRED optsTaggedValue ''SomeType)

-- | The README and the documentation of the module use this type.
data Shape
    = Circle { radius :: Double }
    | Square Double
    | Rectangle Double Double
    | Point
    | Named { label :: Maybe String, shape :: Shape }
  deriving stock (Eq, Show, Generic)

instance FromFRED Shape
instance ToFRED Shape where
    toEncoding = genericToEncoding defaultOptions

data ShapeTH
    = CircleTH { radiusTH :: Double }
    | SquareTH Double
    | RectangleTH Double Double
    | PointTH
  deriving stock (Eq, Show)

deriveFRED defaultOptions { constructorTagModifier = map toLower } ''ShapeTH

newtype Single = Single { unSingle :: Int }
  deriving stock (Eq, Show, Generic)

deriveFRED defaultOptions { tagSingleConstructors = True, unwrapUnaryRecords = True } ''Single

data BadTag = BadTag Int | Other
  deriving stock Generic

badOptions :: Options
badOptions = defaultOptions { constructorTagModifier = ("a b" <>) }

data Colors = Red | Green
  deriving stock (Eq, Show, Generic)

instance FromFRED Colors
instance ToFRED Colors

tests :: TestTree
tests = testGroup "TaggedValue"
    [ testGroup "agree"
        [ testProperty "Nullary: th and generic" $ \x -> thNullaryToFRED x === genericToFRED optsTaggedValue x
        , testProperty "Nullary: value and encoding" $ \x ->
            map encodingToLazyByteString [thNullaryToEncoding x, genericToEncoding optsTaggedValue x] === [bytes x, bytes x]
        , testProperty "Nullary: round trip, th" $ toParseFRED thNullaryParseFRED thNullaryToFRED
        , testProperty "Nullary: round trip, generic" $ toParseFRED (genericParseFRED optsTaggedValue) (genericToFRED optsTaggedValue :: Nullary -> Value)
        , testProperty "SomeType: th and generic" $ \x -> thSomeToFRED x === genericToFRED optsTaggedValue x
        , testProperty "SomeType: encodings" $ \x -> decoded (thSomeToEncoding x) (thSomeToFRED x)
        , testProperty "SomeType: generic encoding" $ \x ->
            encodingToLazyByteString (genericToEncoding optsTaggedValue (x :: SomeType Int)) === encodingToLazyByteString (thSomeToEncoding x)
        , testProperty "SomeType: round trip, th" $ toParseFRED thSomeParseFRED thSomeToFRED
        , testProperty "SomeType: round trip, generic" $ toParseFRED (genericParseFRED optsTaggedValue) (genericToFRED optsTaggedValue :: SomeType Int -> Value)
        ]
    , testGroup "documents"
        [ shapeCase (Circle 1.5) "Circle {\"radius\":1.5}"
        , shapeCase (Square 2.5) "Square 2.5"
        , shapeCase (Rectangle 1.5 2.5) "Rectangle [1.5,2.5]"
        , shapeCase Point ".Point"
        , shapeCase (Named Nothing (Named (Just "x") Point)) "Named {\"label\":null,\"shape\":Named {\"label\":\"x\",\"shape\":.Point}}"
        , testCase "th" $ do
            let shapes = [CircleTH 1.5, SquareTH 2.5, RectangleTH 1.5 2.5, PointTH]
                text = "[circleth {\"radiusTH\":1.5},squareth 2.5,rectangleth [1.5,2.5],.pointth]"
            encode shapes @?= text
            encode (toFRED shapes) @?= text
            eitherDecode text @?= Right shapes
        , testCase "single constructor" $ do
            encode (Single 1) @?= "Single 1"
            eitherDecode "Single 1" @?= Right (Single 1)
            decode "Other 1" @?= (Nothing :: Maybe Single)
        , testCase "enumeration" $ do
            encode [Red, Green] @?= "[\"Red\",\"Green\"]"
            eitherDecode "[\"Red\", .Green, color \"Red\", .Red (a=1)]" @?= Right [Red, Green, Red, Red]
            decode "Red 1" @?= (Nothing :: Maybe Colors)
            decode ".Blue" @?= (Nothing :: Maybe Colors)
            parse thEnumParseFRED (Tag "c2" KM.empty Null) @?= Success C2
            parse gEnumParseFRED (Tag "c2" KM.empty Null) @?= Success C2
        ]
    , testGroup "reading"
        [ testCase "metadata is ignored" $ decode "Circle (color = \"red\") {radius: 1}" @?= Just (Circle 1)
        , testCase "tags inside are ignored" $ decode "Circle cm {radius: cm 1}" @?= Just (Circle 1)
        , testCase "the first tag counts" $ decode "cm Circle {radius: 1}" @?= (Nothing :: Maybe Shape)
        , testCase "bare keys" $ decode "Rectangle [1 2] // c" @?= Just (Rectangle 1 2)
        , testCase "null is a nullary constructor" $ decode "Point null" @?= Just Point
        , testCase "unknown name" $ decode "Triangle 1" @?= (Nothing :: Maybe Shape)
        , testCase "value for a nullary constructor" $ decode "Point 1" @?= (Nothing :: Maybe Shape)
        , testCase "no value for another" $ decode ".Circle" @?= (Nothing :: Maybe Shape)
        , testCase "no tag" $ decode "{radius: 1}" @?= (Nothing :: Maybe Shape)
        , testCase "Maybe" $ do
            decode "[.Point, null, Circle {radius: 1}]" @?= Just [Just Point, Nothing, Just (Circle 1)]
            decode ".Piont" @?= (Nothing :: Maybe (Maybe Shape))
        , testCase "untagged objects that tag their sum types" $
            parse (genericParseFRED defaultOptions { sumEncoding = defaultTaggedObject }) (note "shape" (object ["tag" .= note "t" "Point"]))
                @?= Success Point
        ]
    , testGroup "errors" [testCase "th" (messages thSomeParseFRED), testCase "generic" (messages (genericParseFRED optsTaggedValue))]
    , testCase "a constructor with a name that is not an identifier" $ do
        r <- try (evaluate (L.length (encode (genericToFRED badOptions (BadTag 1)))))
        case r of
            Left (ErrorCall e) -> "a bBadTag" `isInfixOf` e @? e
            Right _            -> assertFailure "no error"
        r' <- try (evaluate (L.length (encodingToLazyByteString (genericToEncoding badOptions Other))))
        case r' of
            Left (ErrorCall e) -> "a bOther" `isInfixOf` e @? e
            Right _            -> assertFailure "no error"
    ]
  where
    bytes = encode . thNullaryToFRED
    note name = Tag name KM.empty

shapeCase :: Shape -> L.ByteString -> TestTree
shapeCase value text = testCase (show value) $ do
    encode value @?= text
    encode (toFRED value) @?= text
    eitherDecode text @?= Right value

decoded :: Encoding -> Value -> Property
decoded e v = counterexample (show text) (eitherDecode text === Right v)
  where text = encodingToLazyByteString e

-- | Both ways to derive say which constructors exist, and what was found.
messages :: (Value -> Parser (SomeType Int)) -> Assertion
messages parser = do
    "nothing 1"         `gives` ["nullary", "unary", "nothing"]
    "{unary: 1}"        `gives` ["Tag", "Object"]
    "unary true"        `gives` ["Number", "Boolean"]
    "record {}"         `gives` ["testone"]
    "product [1]"       `gives` ["length 3", "length 1"]
    "nullary 1"         `gives` ["Null", "Number"]
  where
    gives text parts = case eitherDecode text >>= parseEither parser of
        Left e  -> mapM_ (\part -> part `isInfixOf` e @? (show text ++ ": " ++ e)) parts
        Right v -> assertFailure (show text ++ " gives " ++ show v)
