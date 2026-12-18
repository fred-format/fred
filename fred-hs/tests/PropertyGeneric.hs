{-# LANGUAGE CPP #-}
{-# LANGUAGE NoImplicitPrelude #-}

module PropertyGeneric ( genericTests ) where

import Prelude.Compat

#if !MIN_VERSION_base(4,16,0)
import Data.Semigroup (Option(..))
#endif
import Encoders
import Instances ()
import Test.Tasty (TestTree, testGroup)
import Test.Tasty.QuickCheck (testProperty)
#if !MIN_VERSION_base(4,16,0)
import Test.QuickCheck ( (===) )
import Types
#endif
import PropUtils


genericTests :: TestTree
genericTests =
  testGroup "generic" [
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
      , testGroup "EitherTextInt" [
          testProperty "UntaggedValue" (isUntaggedValueETI . gEitherTextIntToFREDUntaggedValue)
        , testProperty "roundtrip" (toParseFRED gEitherTextIntParseFREDUntaggedValue gEitherTextIntToFREDUntaggedValue)
        ]
      , testGroup "SomeType" [
          testProperty "2ElemArray" (is2ElemArray . gSomeTypeToFRED2ElemArray)
        , testProperty "TaggedObject" (isTaggedObject . gSomeTypeToFREDTaggedObject)
        , testProperty "ObjectWithSingleField" (isObjectWithSingleField . gSomeTypeToFREDObjectWithSingleField)
        , testGroup "roundTrip" [
            testProperty "2ElemArray" (toParseFRED gSomeTypeParseFRED2ElemArray gSomeTypeToFRED2ElemArray)
          , testProperty "TaggedObject" (toParseFRED gSomeTypeParseFREDTaggedObject gSomeTypeToFREDTaggedObject)
          , testProperty "ObjectWithSingleField" (toParseFRED gSomeTypeParseFREDObjectWithSingleField gSomeTypeToFREDObjectWithSingleField)

          , testProperty "2ElemArray unary" (toParseFRED1 gSomeTypeLiftParseFRED2ElemArray gSomeTypeLiftToFRED2ElemArray)
          , testProperty "TaggedObject unary" (toParseFRED1 gSomeTypeLiftParseFREDTaggedObject gSomeTypeLiftToFREDTaggedObject)
          , testProperty "ObjectWithSingleField unary" (toParseFRED1 gSomeTypeLiftParseFREDObjectWithSingleField gSomeTypeLiftToFREDObjectWithSingleField)
          ]
        ]
      , testGroup "OneConstructor" [
          testProperty "default" (isEmptyArray . gOneConstructorToFREDDefault)
        , testProperty "Tagged"  (isTaggedObject . gOneConstructorToFREDTagged)
        , testGroup "roundTrip" [
            testProperty "default" (toParseFRED gOneConstructorParseFREDDefault gOneConstructorToFREDDefault)
          , testProperty "Tagged"  (toParseFRED gOneConstructorParseFREDTagged  gOneConstructorToFREDTagged)
          ]
        ]
#if !MIN_VERSION_base(4,16,0)
      , testGroup "OptionField" [
          testProperty "like Maybe" $
          \x -> gOptionFieldToFRED (OptionField (Option x)) === thMaybeFieldToFRED (MaybeField x)
        , testProperty "roundTrip" (toParseFRED gOptionFieldParseFRED gOptionFieldToFRED)
        ]
#endif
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
      -- , testProperty "ApproxUnwrap" $
      --   gApproxToFREDUnwrap `sameAs` gApproxToEncodingUnwrap
      , testProperty "ApproxDefault" $
        gApproxToFREDDefault `sameAs` gApproxToEncodingDefault

      , testProperty "EitherTextInt UntaggedValue" $
        gEitherTextIntToFREDUntaggedValue `sameAs` gEitherTextIntToEncodingUntaggedValue

      , testProperty "SomeType2ElemArray" $
        gSomeTypeToFRED2ElemArray `sameAs` gSomeTypeToEncoding2ElemArray
      , testProperty "SomeType2ElemArray unary" $
        gSomeTypeLiftToFRED2ElemArray `sameAs1` gSomeTypeLiftToEncoding2ElemArray
      , testProperty "SomeType2ElemArray unary agree" $
        gSomeTypeToEncoding2ElemArray `sameAs1Agree` gSomeTypeLiftToEncoding2ElemArray

      , testProperty "SomeTypeTaggedObject" $
        gSomeTypeToFREDTaggedObject `sameAs` gSomeTypeToEncodingTaggedObject
      , testProperty "SomeTypeTaggedObject unary" $
        gSomeTypeLiftToFREDTaggedObject `sameAs1` gSomeTypeLiftToEncodingTaggedObject
      , testProperty "SomeTypeTaggedObject unary agree" $
        gSomeTypeToEncodingTaggedObject `sameAs1Agree` gSomeTypeLiftToEncodingTaggedObject

      , testProperty "SomeTypeObjectWithSingleField" $
        gSomeTypeToFREDObjectWithSingleField `sameAs` gSomeTypeToEncodingObjectWithSingleField
      , testProperty "SomeTypeObjectWithSingleField unary" $
        gSomeTypeLiftToFREDObjectWithSingleField `sameAs1` gSomeTypeLiftToEncodingObjectWithSingleField
      , testProperty "SomeTypeObjectWithSingleField unary agree" $
        gSomeTypeToEncodingObjectWithSingleField `sameAs1Agree` gSomeTypeLiftToEncodingObjectWithSingleField

      , testProperty "SomeTypeOmitNothingFields" $
        gSomeTypeToFREDOmitNothingFields `sameAs` gSomeTypeToEncodingOmitNothingFields

      , testProperty "OneConstructorDefault" $
        gOneConstructorToFREDDefault `sameAs` gOneConstructorToEncodingDefault
      , testProperty "OneConstructorTagged" $
        gOneConstructorToFREDTagged `sameAs` gOneConstructorToEncodingTagged

#if !MIN_VERSION_base(4,16,0)
      , testProperty "OptionField" $
        gOptionFieldToFRED `sameAs` gOptionFieldToEncoding
#endif
      ]
    ]
