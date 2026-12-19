{-# LANGUAGE NoImplicitPrelude #-}

module Properties (module Properties) where

import Prelude.Compat

import Instances ()
import Test.Tasty (TestTree, testGroup)
import Test.Tasty.QuickCheck (testProperty)
import Test.QuickCheck (Property)
import PropUtils
import PropertyGeneric
import PropertyKeys
import PropertyQC
import PropertyRoundTrip
import PropertyTH


tests :: TestTree
tests = testGroup "properties" [
  testGroup "encode"
    [ testProperty "encodeDouble" encodeDouble
    , testProperty "encodeInteger" encodeInteger
    ]
  , testProperty "read . show = id" roundtripReadShow
  , roundTripTests
  , keysTests
  , testGroup "toFromFRED" [
      testProperty "Integer" (toFromFRED :: Integer -> Property)
    , testProperty "Double" (toFromFRED :: Double -> Property)
    , testProperty "Maybe Integer" (toFromFRED :: Maybe Integer -> Property)
    , testProperty "Either Integer Double" (toFromFRED :: Either Integer Double -> Property)
    , testProperty "Either Integer Integer" (toFromFRED :: Either Integer Integer -> Property)
    ]
  , testGroup "failure messages" [
      testProperty "modify failure" modifyFailureProp
    , testProperty "parserThrowError" parserThrowErrorProp
    , testProperty "parserCatchError" parserCatchErrorProp
    ]
  , genericTests
  , templateHaskellTests
  , quickcheckTests
  ]
