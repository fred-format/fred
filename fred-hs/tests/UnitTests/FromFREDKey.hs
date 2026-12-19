{-# LANGUAGE DerivingVia, GADTs, GeneralizedNewtypeDeriving, OverloadedStrings #-}
module UnitTests.FromFREDKey (fromFREDKeyTests) where

import Test.Tasty (TestTree, testGroup)
import Test.Tasty.HUnit (testCase, Assertion, assertFailure, (@?=))
import Data.Map.Strict (Map)
import qualified Data.Map.Strict as Map
import Data.Ord (Down(..))
import Data.Text (Text)
import Data.Tagged (Tagged)
import Control.Applicative (Const)

import Data.Fred

newtype MyText = MyText Text
    deriving (FromFREDKey)

newtype MyText' = MyText' Text

instance FromFREDKey MyText' where
    fromFREDKey = fmap MyText' fromFREDKey
    fromFREDKeyList = error "not used"

newtype DownText = DownText Text
  deriving (Eq, Ord) via (Down Text)
  deriving FromFRED via Text

-- Regression test for #1169: don't rewrite fmap coerce to coerce
instance FromFREDKey DownText where
  fromFREDKey = fmap w fromFREDKey
    where w = DownText ; {-# NOINLINE w #-}

fromFREDKeyTests :: TestTree
fromFREDKeyTests = testGroup "FromFREDKey" $ fmap (testCase "-") fromFREDKeyAssertions

fromFREDKeyAssertions :: [Assertion]
fromFREDKeyAssertions =
    [ assertIsCoerce  "Text"            (fromFREDKey :: FromFREDKeyFunction Text)
    , assertIsCoerce  "Tagged Int Text" (fromFREDKey :: FromFREDKeyFunction (Tagged Int Text))
    , assertIsCoerce  "MyText"          (fromFREDKey :: FromFREDKeyFunction MyText)

    , assertIsText    "MyText'"         (fromFREDKey :: FromFREDKeyFunction MyText')
    , assertIsCoerce  "Const Text"      (fromFREDKey :: FromFREDKeyFunction (Const Text ()))

    , assertDecodedMapIsValid
    ]
  where
    assertIsCoerce :: String -> FromFREDKeyFunction a -> Assertion
    assertIsCoerce _ FromFREDKeyCoerce = pure ()
    assertIsCoerce n _                 = assertFailure n

    assertIsText :: String -> FromFREDKeyFunction a -> Assertion
    assertIsText _ (FromFREDKeyText _) = pure ()
    assertIsText n _               = assertFailure n

-- Regression test for #1169 (see FromFREDKey DownText)
assertDecodedMapIsValid :: Assertion
assertDecodedMapIsValid = fmap Map.valid decodedMap @?= Just True
  where
    decodedMap = decode "{\"a\":\"a\",\"b\":\"b\"}" :: Maybe (Map DownText Text)
