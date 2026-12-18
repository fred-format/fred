{-# LANGUAGE CPP #-}
{-# LANGUAGE NoImplicitPrelude #-}

module PropertyTH ( templateHaskellTests ) where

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


templateHaskellTests :: TestTree
templateHaskellTests =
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
      , testGroup "EitherTextInt" [
          testProperty "UntaggedValue" (isUntaggedValueETI . thEitherTextIntToFREDUntaggedValue)
        , testProperty "roundtrip" (toParseFRED thEitherTextIntParseFREDUntaggedValue thEitherTextIntToFREDUntaggedValue)
        ]
      , testGroup "SomeType" [
          testProperty "2ElemArray" (is2ElemArray . thSomeTypeToFRED2ElemArray)
        , testProperty "TaggedObject" (isTaggedObject . thSomeTypeToFREDTaggedObject)
        , testProperty "ObjectWithSingleField" (isObjectWithSingleField . thSomeTypeToFREDObjectWithSingleField)
        , testGroup "roundTrip" [
            testProperty "2ElemArray" (toParseFRED thSomeTypeParseFRED2ElemArray thSomeTypeToFRED2ElemArray)
          , testProperty "TaggedObject" (toParseFRED thSomeTypeParseFREDTaggedObject thSomeTypeToFREDTaggedObject)
          , testProperty "ObjectWithSingleField" (toParseFRED thSomeTypeParseFREDObjectWithSingleField thSomeTypeToFREDObjectWithSingleField)

          , testProperty "2ElemArray unary" (toParseFRED1 thSomeTypeLiftParseFRED2ElemArray thSomeTypeLiftToFRED2ElemArray)
          , testProperty "TaggedObject unary" (toParseFRED1 thSomeTypeLiftParseFREDTaggedObject thSomeTypeLiftToFREDTaggedObject)
          , testProperty "ObjectWithSingleField unary" (toParseFRED1 thSomeTypeLiftParseFREDObjectWithSingleField thSomeTypeLiftToFREDObjectWithSingleField)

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
      , testGroup "OneConstructor" [
          testProperty "default" (isEmptyArray . thOneConstructorToFREDDefault)
        , testProperty "Tagged"  (isTaggedObject . thOneConstructorToFREDTagged)
        , testGroup "roundTrip" [
            testProperty "default" (toParseFRED thOneConstructorParseFREDDefault thOneConstructorToFREDDefault)
          , testProperty "Tagged"  (toParseFRED thOneConstructorParseFREDTagged  thOneConstructorToFREDTagged)
          ]
        ]
#if !MIN_VERSION_base(4,16,0)
      , testGroup "OptionField" [
          testProperty "like Maybe" $
          \x -> thOptionFieldToFRED (OptionField (Option x)) === thMaybeFieldToFRED (MaybeField x)
        , testProperty "roundTrip" (toParseFRED thOptionFieldParseFRED thOptionFieldToFRED)
        ]
#endif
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

      , testProperty "EitherTextInt UntaggedValue" $
        thEitherTextIntToFREDUntaggedValue `sameAs` thEitherTextIntToEncodingUntaggedValue

      , testProperty "SomeType2ElemArray" $
        thSomeTypeToFRED2ElemArray `sameAs` thSomeTypeToEncoding2ElemArray
      , testProperty "SomeType2ElemArray unary" $
        thSomeTypeLiftToFRED2ElemArray `sameAs1` thSomeTypeLiftToEncoding2ElemArray
      , testProperty "SomeType2ElemArray unary agree" $
        thSomeTypeToEncoding2ElemArray `sameAs1Agree` thSomeTypeLiftToEncoding2ElemArray

      , testProperty "SomeTypeTaggedObject" $
        thSomeTypeToFREDTaggedObject `sameAs` thSomeTypeToEncodingTaggedObject
      , testProperty "SomeTypeTaggedObject unary" $
        thSomeTypeLiftToFREDTaggedObject `sameAs1` thSomeTypeLiftToEncodingTaggedObject
      , testProperty "SomeTypeTaggedObject unary agree" $
        thSomeTypeToEncodingTaggedObject `sameAs1Agree` thSomeTypeLiftToEncodingTaggedObject

      , testProperty "SomeTypeObjectWithSingleField" $
        thSomeTypeToFREDObjectWithSingleField `sameAs` thSomeTypeToEncodingObjectWithSingleField
      , testProperty "SomeTypeObjectWithSingleField unary" $
        thSomeTypeLiftToFREDObjectWithSingleField `sameAs1` thSomeTypeLiftToEncodingObjectWithSingleField
      , testProperty "SomeTypeObjectWithSingleField unary agree" $
        thSomeTypeToEncodingObjectWithSingleField `sameAs1Agree` thSomeTypeLiftToEncodingObjectWithSingleField

      , testProperty "OneConstructorDefault" $
        thOneConstructorToFREDDefault `sameAs` thOneConstructorToEncodingDefault
      , testProperty "OneConstructorTagged" $
        thOneConstructorToFREDTagged `sameAs` thOneConstructorToEncodingTagged

#if !MIN_VERSION_base(4,16,0)
      , testProperty "OptionField" $
        thOptionFieldToFRED `sameAs` thOptionFieldToEncoding
#endif
      ]
    ]
