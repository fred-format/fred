{-# LANGUAGE CPP #-}
{-# LANGUAGE NoImplicitPrelude #-}

module DataFamilies.Properties (tests) where

import Prelude.Compat

import DataFamilies.Encoders
import DataFamilies.Instances ()
import PropUtils


import Test.Tasty (TestTree, testGroup)
import Test.Tasty.QuickCheck (testProperty)

--------------------------------------------------------------------------------

tests :: TestTree
tests = testGroup "data families" [
    testGroup "template-haskell" [
      testGroup "toFRED" [
        testGroup "Nullary" [
            testProperty "string" (isString . thNullaryToFREDString)
          , testProperty "2ElemArray" (is2ElemArray . thNullaryToFRED2ElemArray)
          , testProperty "TaggedObject" (isNullaryTaggedObject . thNullaryToFREDTaggedObject)
          , testProperty "ObjectWithSingleField" (isObjectWithSingleField . thNullaryToFREDObjectWithSingleField)
          , testGroup "roundTrip" [
              testProperty "string" (toParseFRED thNullaryParseFREDString thNullaryToFREDString)
            , testProperty "2ElemArray" (toParseFRED thNullaryParseFRED2ElemArray thNullaryToFRED2ElemArray)
            , testProperty "TaggedObject" (toParseFRED thNullaryParseFREDTaggedObject thNullaryToFREDTaggedObject)
            , testProperty "ObjectWithSingleField" (toParseFRED thNullaryParseFREDObjectWithSingleField thNullaryToFREDObjectWithSingleField)
            ]
        ]
      , testGroup "SomeType" [
          testProperty "2ElemArray" (is2ElemArray . thSomeTypeToFRED2ElemArray)
        , testProperty "TaggedObject" (isTaggedObject . thSomeTypeToFREDTaggedObject)
        , testProperty "ObjectWithSingleField" (isObjectWithSingleField . thSomeTypeToFREDObjectWithSingleField)
        , testGroup "roundTrip" [
            testProperty "2ElemArray" (toParseFRED thSomeTypeParseFRED2ElemArray thSomeTypeToFRED2ElemArray)
          , testProperty "TaggedObject" (toParseFRED thSomeTypeParseFREDTaggedObject thSomeTypeToFREDTaggedObject)
          , testProperty "ObjectWithSingleField" (toParseFRED thSomeTypeParseFREDObjectWithSingleField thSomeTypeToFREDObjectWithSingleField)
          ]
        ]
      , testGroup "Approx" [
          testProperty "string"                (isString                . thApproxToFREDUnwrap)
        , testProperty "ObjectWithSingleField" (isObjectWithSingleField . thApproxToFREDDefault)
        , testGroup "roundTrip" [
            testProperty "string"                (toParseFRED thApproxParseFREDUnwrap  thApproxToFREDUnwrap)
          , testProperty "ObjectWithSingleField" (toParseFRED thApproxParseFREDDefault thApproxToFREDDefault)
          ]
        ]
      , testGroup "GADT" [
          testProperty "string"                (isString                . thGADTToFREDUnwrap)
        , testProperty "ObjectWithSingleField" (isObjectWithSingleField . thGADTToFREDDefault)
        , testGroup "roundTrip" [
            testProperty "string"                (toParseFRED thGADTParseFREDUnwrap  thGADTToFREDUnwrap)
          , testProperty "ObjectWithSingleField" (toParseFRED thGADTParseFREDDefault thGADTToFREDDefault)
          ]
        ]
      ]
    , testGroup "toEncoding" [
        testProperty "NullaryString" $
        thNullaryToFREDString `sameAs` thNullaryToEncodingString
      , testProperty "Nullary2ElemArray" $
        thNullaryToFRED2ElemArray `sameAs` thNullaryToEncoding2ElemArray
      , testProperty "NullaryTaggedObject" $
        thNullaryToFREDTaggedObject `sameAs` thNullaryToEncodingTaggedObject
      , testProperty "NullaryObjectWithSingleField" $
        thNullaryToFREDObjectWithSingleField `sameAs`
        thNullaryToEncodingObjectWithSingleField
      , testProperty "ApproxUnwrap" $
        thApproxToFREDUnwrap `sameAs` thApproxToEncodingUnwrap
      , testProperty "ApproxDefault" $
        thApproxToFREDDefault `sameAs` thApproxToEncodingDefault
      , testProperty "SomeType2ElemArray" $
        thSomeTypeToFRED2ElemArray `sameAs` thSomeTypeToEncoding2ElemArray
      , testProperty "SomeTypeTaggedObject" $
        thSomeTypeToFREDTaggedObject `sameAs` thSomeTypeToEncodingTaggedObject
      , testProperty "SomeTypeObjectWithSingleField" $
        thSomeTypeToFREDObjectWithSingleField `sameAs`
        thSomeTypeToEncodingObjectWithSingleField
      ]
    ]

  , testGroup "generics" [
      testGroup "toFRED" [
        testGroup "Nullary" [
            testProperty "string" (isString . gNullaryToFREDString)
          , testProperty "2ElemArray" (is2ElemArray . gNullaryToFRED2ElemArray)
          , testProperty "TaggedObject" (isNullaryTaggedObject . gNullaryToFREDTaggedObject)
          , testProperty "ObjectWithSingleField" (isObjectWithSingleField . gNullaryToFREDObjectWithSingleField)
          , testGroup "roundTrip" [
              testProperty "string" (toParseFRED gNullaryParseFREDString gNullaryToFREDString)
            , testProperty "2ElemArray" (toParseFRED gNullaryParseFRED2ElemArray gNullaryToFRED2ElemArray)
            , testProperty "TaggedObject" (toParseFRED gNullaryParseFREDTaggedObject gNullaryToFREDTaggedObject)
            , testProperty "ObjectWithSingleField" (toParseFRED gNullaryParseFREDObjectWithSingleField gNullaryToFREDObjectWithSingleField)
            ]
        ]
      , testGroup "SomeType" [
          testProperty "2ElemArray" (is2ElemArray . gSomeTypeToFRED2ElemArray)
        , testProperty "TaggedObject" (isTaggedObject . gSomeTypeToFREDTaggedObject)
        , testProperty "ObjectWithSingleField" (isObjectWithSingleField . gSomeTypeToFREDObjectWithSingleField)
        , testGroup "roundTrip" [
            testProperty "2ElemArray" (toParseFRED gSomeTypeParseFRED2ElemArray gSomeTypeToFRED2ElemArray)
          , testProperty "TaggedObject" (toParseFRED gSomeTypeParseFREDTaggedObject gSomeTypeToFREDTaggedObject)
          , testProperty "ObjectWithSingleField" (toParseFRED gSomeTypeParseFREDObjectWithSingleField gSomeTypeToFREDObjectWithSingleField)
          ]
        ]
      , testGroup "Approx" [
          testProperty "string"                (isString                . gApproxToFREDUnwrap)
        , testProperty "ObjectWithSingleField" (isObjectWithSingleField . gApproxToFREDDefault)
        , testGroup "roundTrip" [
            testProperty "string"                (toParseFRED gApproxParseFREDUnwrap  gApproxToFREDUnwrap)
          , testProperty "ObjectWithSingleField" (toParseFRED gApproxParseFREDDefault gApproxToFREDDefault)
          ]
        ]
      ]
    , testGroup "toEncoding" [
        testProperty "NullaryString" $
        gNullaryToFREDString `sameAs` gNullaryToEncodingString
      , testProperty "Nullary2ElemArray" $
        gNullaryToFRED2ElemArray `sameAs` gNullaryToEncoding2ElemArray
      , testProperty "NullaryTaggedObject" $
        gNullaryToFREDTaggedObject `sameAs` gNullaryToEncodingTaggedObject
      , testProperty "NullaryObjectWithSingleField" $
        gNullaryToFREDObjectWithSingleField `sameAs`
        gNullaryToEncodingObjectWithSingleField
      , testProperty "ApproxUnwrap" $
        gApproxToFREDUnwrap `sameAs` gApproxToEncodingUnwrap
      , testProperty "ApproxDefault" $
        gApproxToFREDDefault `sameAs` gApproxToEncodingDefault
      , testProperty "SomeType2ElemArray" $
        gSomeTypeToFRED2ElemArray `sameAs` gSomeTypeToEncoding2ElemArray
      , testProperty "SomeTypeTaggedObject" $
        gSomeTypeToFREDTaggedObject `sameAs` gSomeTypeToEncodingTaggedObject
      , testProperty "SomeTypeObjectWithSingleField" $
        gSomeTypeToFREDObjectWithSingleField `sameAs`
        gSomeTypeToEncodingObjectWithSingleField
      ]
    ]
  ]
