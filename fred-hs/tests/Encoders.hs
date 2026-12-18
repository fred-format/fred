{-# LANGUAGE CPP #-}
{-# LANGUAGE EmptyCase #-}
{-# LANGUAGE GADTs #-}
{-# LANGUAGE NoImplicitPrelude #-}
{-# LANGUAGE TemplateHaskell #-}
{-# OPTIONS_GHC -ddump-splices -ddump-to-file #-}

module Encoders (module Encoders) where

import Prelude.Compat

import Data.Fred.TH
import Data.Fred.Types
import qualified Data.Fred.Key as Key
import Options
import Types

--------------------------------------------------------------------------------
-- Nullary encoders/decoders
--------------------------------------------------------------------------------

thNullaryToFREDString :: Nullary -> Value
thNullaryToFREDString = $(mkToFRED defaultOptions ''Nullary)

thNullaryToEncodingString :: Nullary -> Encoding
thNullaryToEncodingString = $(mkToEncoding defaultOptions ''Nullary)

thNullaryParseFREDString :: Value -> Parser Nullary
thNullaryParseFREDString = $(mkParseFRED defaultOptions ''Nullary)


thNullaryToFRED2ElemArray :: Nullary -> Value
thNullaryToFRED2ElemArray = $(mkToFRED opts2ElemArray ''Nullary)

thNullaryToEncoding2ElemArray :: Nullary -> Encoding
thNullaryToEncoding2ElemArray = $(mkToEncoding opts2ElemArray ''Nullary)

thNullaryParseFRED2ElemArray :: Value -> Parser Nullary
thNullaryParseFRED2ElemArray = $(mkParseFRED opts2ElemArray ''Nullary)


thNullaryToFREDTaggedObject :: Nullary -> Value
thNullaryToFREDTaggedObject = $(mkToFRED optsTaggedObject ''Nullary)

thNullaryToEncodingTaggedObject :: Nullary -> Encoding
thNullaryToEncodingTaggedObject = $(mkToEncoding optsTaggedObject ''Nullary)

thNullaryParseFREDTaggedObject :: Value -> Parser Nullary
thNullaryParseFREDTaggedObject = $(mkParseFRED optsTaggedObject ''Nullary)


thNullaryToFREDObjectWithSingleField :: Nullary -> Value
thNullaryToFREDObjectWithSingleField =
  $(mkToFRED optsObjectWithSingleField ''Nullary)

thNullaryToEncodingObjectWithSingleField :: Nullary -> Encoding
thNullaryToEncodingObjectWithSingleField =
  $(mkToEncoding optsObjectWithSingleField ''Nullary)

thNullaryParseFREDObjectWithSingleField :: Value -> Parser Nullary
thNullaryParseFREDObjectWithSingleField = $(mkParseFRED optsObjectWithSingleField ''Nullary)

gNullaryToFREDString :: Nullary -> Value
gNullaryToFREDString = genericToFRED defaultOptions

gNullaryToEncodingString :: Nullary -> Encoding
gNullaryToEncodingString = genericToEncoding defaultOptions

gNullaryParseFREDString :: Value -> Parser Nullary
gNullaryParseFREDString = genericParseFRED defaultOptions


gNullaryToFRED2ElemArray :: Nullary -> Value
gNullaryToFRED2ElemArray = genericToFRED opts2ElemArray

gNullaryToEncoding2ElemArray :: Nullary -> Encoding
gNullaryToEncoding2ElemArray = genericToEncoding opts2ElemArray

gNullaryParseFRED2ElemArray :: Value -> Parser Nullary
gNullaryParseFRED2ElemArray = genericParseFRED opts2ElemArray


gNullaryToFREDTaggedObject :: Nullary -> Value
gNullaryToFREDTaggedObject = genericToFRED optsTaggedObject

gNullaryToEncodingTaggedObject :: Nullary -> Encoding
gNullaryToEncodingTaggedObject = genericToEncoding optsTaggedObject

gNullaryParseFREDTaggedObject :: Value -> Parser Nullary
gNullaryParseFREDTaggedObject = genericParseFRED optsTaggedObject


gNullaryToFREDObjectWithSingleField :: Nullary -> Value
gNullaryToFREDObjectWithSingleField = genericToFRED optsObjectWithSingleField

gNullaryToEncodingObjectWithSingleField :: Nullary -> Encoding
gNullaryToEncodingObjectWithSingleField = genericToEncoding optsObjectWithSingleField

gNullaryParseFREDObjectWithSingleField :: Value -> Parser Nullary
gNullaryParseFREDObjectWithSingleField = genericParseFRED optsObjectWithSingleField

keyOptions :: FREDKeyOptions
keyOptions = defaultFREDKeyOptions { keyModifier = ('k' :) }

gNullaryToFREDKey :: Nullary -> Either String Key
gNullaryToFREDKey x = case genericToFREDKey keyOptions of
  ToFREDKeyText p _ -> Right (p x)
  _ -> Left "Should be a ToFREDKeyText"

gNullaryFromFREDKey :: Key -> Parser Nullary
gNullaryFromFREDKey t = case genericFromFREDKey keyOptions of
  FromFREDKeyTextParser p -> p (Key.toText t)
  _ -> fail "Not a TextParser"

--------------------------------------------------------------------------------
-- SomeType encoders/decoders
--------------------------------------------------------------------------------

-- Unary types
type LiftToFRED f a =
    (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> f a -> Value
type LiftToEncoding f a =
    (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding) -> f a -> Encoding
type LiftParseFRED f a =
    Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser (f a)

thSomeTypeToFRED2ElemArray :: SomeType Int -> Value
thSomeTypeToFRED2ElemArray = $(mkToFRED opts2ElemArray ''SomeType)

thSomeTypeToEncoding2ElemArray :: SomeType Int -> Encoding
thSomeTypeToEncoding2ElemArray = $(mkToEncoding opts2ElemArray ''SomeType)

thSomeTypeLiftToFRED2ElemArray :: LiftToFRED SomeType a
thSomeTypeLiftToFRED2ElemArray = $(mkLiftToFRED opts2ElemArray ''SomeType)

thSomeTypeLiftToEncoding2ElemArray :: LiftToEncoding SomeType a
thSomeTypeLiftToEncoding2ElemArray = $(mkLiftToEncoding opts2ElemArray ''SomeType)

thSomeTypeParseFRED2ElemArray :: Value -> Parser (SomeType Int)
thSomeTypeParseFRED2ElemArray = $(mkParseFRED opts2ElemArray ''SomeType)

thSomeTypeLiftParseFRED2ElemArray :: LiftParseFRED SomeType a
thSomeTypeLiftParseFRED2ElemArray = $(mkLiftParseFRED opts2ElemArray ''SomeType)


thSomeTypeToFREDTaggedObject :: SomeType Int -> Value
thSomeTypeToFREDTaggedObject = $(mkToFRED optsTaggedObject ''SomeType)

thSomeTypeToEncodingTaggedObject :: SomeType Int -> Encoding
thSomeTypeToEncodingTaggedObject = $(mkToEncoding optsTaggedObject ''SomeType)

thSomeTypeLiftToFREDTaggedObject :: LiftToFRED SomeType a
thSomeTypeLiftToFREDTaggedObject = $(mkLiftToFRED optsTaggedObject ''SomeType)

thSomeTypeLiftToEncodingTaggedObject :: LiftToEncoding SomeType a
thSomeTypeLiftToEncodingTaggedObject = $(mkLiftToEncoding optsTaggedObject ''SomeType)

thSomeTypeParseFREDTaggedObject :: Value -> Parser (SomeType Int)
thSomeTypeParseFREDTaggedObject = $(mkParseFRED optsTaggedObject ''SomeType)

thSomeTypeLiftParseFREDTaggedObject :: LiftParseFRED SomeType a
thSomeTypeLiftParseFREDTaggedObject = $(mkLiftParseFRED optsTaggedObject ''SomeType)


thSomeTypeToFREDObjectWithSingleField :: SomeType Int -> Value
thSomeTypeToFREDObjectWithSingleField = $(mkToFRED optsObjectWithSingleField ''SomeType)

thSomeTypeToEncodingObjectWithSingleField :: SomeType Int -> Encoding
thSomeTypeToEncodingObjectWithSingleField = $(mkToEncoding optsObjectWithSingleField ''SomeType)

thSomeTypeLiftToFREDObjectWithSingleField :: LiftToFRED SomeType a
thSomeTypeLiftToFREDObjectWithSingleField = $(mkLiftToFRED optsObjectWithSingleField ''SomeType)

thSomeTypeLiftToEncodingObjectWithSingleField :: LiftToEncoding SomeType a
thSomeTypeLiftToEncodingObjectWithSingleField = $(mkLiftToEncoding optsObjectWithSingleField ''SomeType)

thSomeTypeParseFREDObjectWithSingleField :: Value -> Parser (SomeType Int)
thSomeTypeParseFREDObjectWithSingleField = $(mkParseFRED optsObjectWithSingleField ''SomeType)

thSomeTypeLiftParseFREDObjectWithSingleField :: LiftParseFRED SomeType a
thSomeTypeLiftParseFREDObjectWithSingleField = $(mkLiftParseFRED optsObjectWithSingleField ''SomeType)


gSomeTypeToFRED2ElemArray :: SomeType Int -> Value
gSomeTypeToFRED2ElemArray = genericToFRED opts2ElemArray

gSomeTypeToEncoding2ElemArray :: SomeType Int -> Encoding
gSomeTypeToEncoding2ElemArray = genericToEncoding opts2ElemArray

gSomeTypeParseFRED2ElemArray :: Value -> Parser (SomeType Int)
gSomeTypeParseFRED2ElemArray = genericParseFRED opts2ElemArray

gSomeTypeLiftToEncoding2ElemArray :: LiftToEncoding SomeType a
gSomeTypeLiftToEncoding2ElemArray = genericLiftToEncoding opts2ElemArray

gSomeTypeLiftToFRED2ElemArray :: LiftToFRED SomeType a
gSomeTypeLiftToFRED2ElemArray = genericLiftToFRED opts2ElemArray

gSomeTypeLiftParseFRED2ElemArray :: LiftParseFRED SomeType a
gSomeTypeLiftParseFRED2ElemArray = genericLiftParseFRED opts2ElemArray


gSomeTypeToFREDTaggedObject :: SomeType Int -> Value
gSomeTypeToFREDTaggedObject = genericToFRED optsTaggedObject

gSomeTypeToEncodingTaggedObject :: SomeType Int -> Encoding
gSomeTypeToEncodingTaggedObject = genericToEncoding optsTaggedObject

gSomeTypeParseFREDTaggedObject :: Value -> Parser (SomeType Int)
gSomeTypeParseFREDTaggedObject = genericParseFRED optsTaggedObject

gSomeTypeLiftToEncodingTaggedObject :: LiftToEncoding SomeType a
gSomeTypeLiftToEncodingTaggedObject = genericLiftToEncoding optsTaggedObject

gSomeTypeLiftToFREDTaggedObject :: LiftToFRED SomeType a
gSomeTypeLiftToFREDTaggedObject = genericLiftToFRED optsTaggedObject

gSomeTypeLiftParseFREDTaggedObject :: LiftParseFRED SomeType a
gSomeTypeLiftParseFREDTaggedObject = genericLiftParseFRED optsTaggedObject


gSomeTypeToFREDObjectWithSingleField :: SomeType Int -> Value
gSomeTypeToFREDObjectWithSingleField = genericToFRED optsObjectWithSingleField

gSomeTypeToEncodingObjectWithSingleField :: SomeType Int -> Encoding
gSomeTypeToEncodingObjectWithSingleField = genericToEncoding optsObjectWithSingleField

gSomeTypeParseFREDObjectWithSingleField :: Value -> Parser (SomeType Int)
gSomeTypeParseFREDObjectWithSingleField = genericParseFRED optsObjectWithSingleField

gSomeTypeLiftToEncodingObjectWithSingleField :: LiftToEncoding SomeType a
gSomeTypeLiftToEncodingObjectWithSingleField = genericLiftToEncoding optsObjectWithSingleField

gSomeTypeLiftToFREDObjectWithSingleField :: LiftToFRED SomeType a
gSomeTypeLiftToFREDObjectWithSingleField = genericLiftToFRED optsObjectWithSingleField

gSomeTypeLiftParseFREDObjectWithSingleField :: LiftParseFRED SomeType a
gSomeTypeLiftParseFREDObjectWithSingleField = genericLiftParseFRED optsObjectWithSingleField


gSomeTypeToFREDOmitNothingFields :: SomeType Int -> Value
gSomeTypeToFREDOmitNothingFields = genericToFRED optsOmitNothingFields

gSomeTypeToEncodingOmitNothingFields :: SomeType Int -> Encoding
gSomeTypeToEncodingOmitNothingFields = genericToEncoding optsOmitNothingFields


thSomeTypeParseFREDRejectUnknownFields :: Value -> Parser (SomeType Int)
thSomeTypeParseFREDRejectUnknownFields = $(mkParseFRED optsRejectUnknownFields ''SomeType)

gSomeTypeParseFREDRejectUnknownFields :: Value -> Parser (SomeType Int)
gSomeTypeParseFREDRejectUnknownFields = genericParseFRED optsRejectUnknownFields


--------------------------------------------------------------------------------
-- Foo decoders
--------------------------------------------------------------------------------

thFooParseFREDRejectUnknownFields :: Value -> Parser Foo
thFooParseFREDRejectUnknownFields = $(mkParseFRED optsRejectUnknownFields ''Foo)

gFooParseFREDRejectUnknownFields :: Value -> Parser Foo
gFooParseFREDRejectUnknownFields = genericParseFRED optsRejectUnknownFields


thFooParseFREDRejectUnknownFieldsTagged :: Value -> Parser Foo
thFooParseFREDRejectUnknownFieldsTagged = $(mkParseFRED optsRejectUnknownFieldsTagged ''Foo)

gFooParseFREDRejectUnknownFieldsTagged :: Value -> Parser Foo
gFooParseFREDRejectUnknownFieldsTagged = genericParseFRED optsRejectUnknownFieldsTagged


--------------------------------------------------------------------------------
-- Option fields
--------------------------------------------------------------------------------

#if !MIN_VERSION_base(4,16,0)
thOptionFieldToFRED :: OptionField -> Value
thOptionFieldToFRED = $(mkToFRED optsOptionField 'OptionField)

thOptionFieldToEncoding :: OptionField -> Encoding
thOptionFieldToEncoding = $(mkToEncoding optsOptionField 'OptionField)

thOptionFieldParseFRED :: Value -> Parser OptionField
thOptionFieldParseFRED = $(mkParseFRED optsOptionField 'OptionField)

gOptionFieldToFRED :: OptionField -> Value
gOptionFieldToFRED = genericToFRED optsOptionField

gOptionFieldToEncoding :: OptionField -> Encoding
gOptionFieldToEncoding = genericToEncoding optsOptionField

gOptionFieldParseFRED :: Value -> Parser OptionField
gOptionFieldParseFRED = genericParseFRED optsOptionField
#endif

thMaybeFieldToFRED :: MaybeField -> Value
thMaybeFieldToFRED = $(mkToFRED optsOptionField 'MaybeField)

-------------------------------------------------------------------------------
-- EitherTextInt encoders/decodes
-------------------------------------------------------------------------------

thEitherTextIntToFREDUntaggedValue :: EitherTextInt -> Value
thEitherTextIntToFREDUntaggedValue = $(mkToFRED optsUntaggedValue ''EitherTextInt)

thEitherTextIntToEncodingUntaggedValue :: EitherTextInt -> Encoding
thEitherTextIntToEncodingUntaggedValue = $(mkToEncoding optsUntaggedValue ''EitherTextInt)

thEitherTextIntParseFREDUntaggedValue :: Value -> Parser EitherTextInt
thEitherTextIntParseFREDUntaggedValue = $(mkParseFRED optsUntaggedValue ''EitherTextInt)


gEitherTextIntToFREDUntaggedValue :: EitherTextInt -> Value
gEitherTextIntToFREDUntaggedValue = genericToFRED optsUntaggedValue

gEitherTextIntToEncodingUntaggedValue :: EitherTextInt -> Encoding
gEitherTextIntToEncodingUntaggedValue = genericToEncoding optsUntaggedValue

gEitherTextIntParseFREDUntaggedValue :: Value -> Parser EitherTextInt
gEitherTextIntParseFREDUntaggedValue = genericParseFRED optsUntaggedValue

--------------------------------------------------------------------------------
-- Approx encoders/decoders
--------------------------------------------------------------------------------

thApproxToFREDUnwrap :: Approx String -> Value
thApproxToFREDUnwrap = $(mkToFRED optsUnwrapUnaryRecords ''Approx)

thApproxToEncodingUnwrap :: Approx String -> Encoding
thApproxToEncodingUnwrap = $(mkToEncoding optsUnwrapUnaryRecords ''Approx)

thApproxParseFREDUnwrap :: Value -> Parser (Approx String)
thApproxParseFREDUnwrap = $(mkParseFRED optsUnwrapUnaryRecords ''Approx)


thApproxToFREDDefault :: Approx String -> Value
thApproxToFREDDefault = $(mkToFRED defaultOptions ''Approx)

thApproxToEncodingDefault :: Approx String -> Encoding
thApproxToEncodingDefault = $(mkToEncoding defaultOptions ''Approx)

thApproxParseFREDDefault :: Value -> Parser (Approx String)
thApproxParseFREDDefault = $(mkParseFRED defaultOptions ''Approx)

gApproxToFREDUnwrap :: Approx String -> Value
gApproxToFREDUnwrap = genericToFRED optsUnwrapUnaryRecords

gApproxToEncodingUnwrap :: Approx String -> Encoding
gApproxToEncodingUnwrap = genericToEncoding optsUnwrapUnaryRecords

gApproxParseFREDUnwrap :: Value -> Parser (Approx String)
gApproxParseFREDUnwrap = genericParseFRED optsUnwrapUnaryRecords


gApproxToFREDDefault :: Approx String -> Value
gApproxToFREDDefault = genericToFRED defaultOptions

gApproxToEncodingDefault :: Approx String -> Encoding
gApproxToEncodingDefault = genericToEncoding defaultOptions

gApproxParseFREDDefault :: Value -> Parser (Approx String)
gApproxParseFREDDefault = genericParseFRED defaultOptions

--------------------------------------------------------------------------------
-- GADT encoders/decoders
--------------------------------------------------------------------------------

thGADTToFREDUnwrap :: GADT String -> Value
thGADTToFREDUnwrap = $(mkToFRED optsUnwrapUnaryRecords ''GADT)

thGADTToEncodingUnwrap :: GADT String -> Encoding
thGADTToEncodingUnwrap = $(mkToEncoding optsUnwrapUnaryRecords ''GADT)

thGADTParseFREDUnwrap :: Value -> Parser (GADT String)
thGADTParseFREDUnwrap = $(mkParseFRED optsUnwrapUnaryRecords ''GADT)


thGADTToFREDDefault :: GADT String -> Value
thGADTToFREDDefault = $(mkToFRED defaultOptions ''GADT)

thGADTToEncodingDefault :: GADT String -> Encoding
thGADTToEncodingDefault = $(mkToEncoding defaultOptions ''GADT)

thGADTParseFREDDefault :: Value -> Parser (GADT String)
thGADTParseFREDDefault = $(mkParseFRED defaultOptions ''GADT)

--------------------------------------------------------------------------------
-- NoConstructors encoders/decoders
--------------------------------------------------------------------------------

thNoConstructorsToFREDDefault :: NoConstructors -> Value
thNoConstructorsToFREDDefault = $(mkToFRED defaultOptions ''NoConstructors)

thNoConstructorsToEncodingDefault :: NoConstructors -> Encoding
thNoConstructorsToEncodingDefault = $(mkToEncoding defaultOptions ''NoConstructors)

thNoConstructorsParseFREDDefault :: Value -> Parser NoConstructors
thNoConstructorsParseFREDDefault = $(mkParseFRED defaultOptions ''NoConstructors)


gNoConstructorsToFREDDefault :: NoConstructors -> Value
gNoConstructorsToFREDDefault = genericToFRED defaultOptions

gNoConstructorsToEncodingDefault :: NoConstructors -> Encoding
gNoConstructorsToEncodingDefault = genericToEncoding defaultOptions

gNoConstructorsParseFREDDefault :: Value -> Parser NoConstructors
gNoConstructorsParseFREDDefault = genericParseFRED defaultOptions

--------------------------------------------------------------------------------
-- OneConstructor encoders/decoders
--------------------------------------------------------------------------------

thOneConstructorToFREDDefault :: OneConstructor -> Value
thOneConstructorToFREDDefault = $(mkToFRED defaultOptions ''OneConstructor)

thOneConstructorToEncodingDefault :: OneConstructor -> Encoding
thOneConstructorToEncodingDefault = $(mkToEncoding defaultOptions ''OneConstructor)

thOneConstructorParseFREDDefault :: Value -> Parser OneConstructor
thOneConstructorParseFREDDefault = $(mkParseFRED defaultOptions ''OneConstructor)

thOneConstructorToFREDTagged :: OneConstructor -> Value
thOneConstructorToFREDTagged = $(mkToFRED optsTagSingleConstructors ''OneConstructor)

thOneConstructorToEncodingTagged :: OneConstructor -> Encoding
thOneConstructorToEncodingTagged = $(mkToEncoding optsTagSingleConstructors ''OneConstructor)

thOneConstructorParseFREDTagged :: Value -> Parser OneConstructor
thOneConstructorParseFREDTagged = $(mkParseFRED optsTagSingleConstructors ''OneConstructor)


gOneConstructorToFREDDefault :: OneConstructor -> Value
gOneConstructorToFREDDefault = genericToFRED defaultOptions

gOneConstructorToEncodingDefault :: OneConstructor -> Encoding
gOneConstructorToEncodingDefault = genericToEncoding defaultOptions

gOneConstructorParseFREDDefault :: Value -> Parser OneConstructor
gOneConstructorParseFREDDefault = genericParseFRED defaultOptions

gOneConstructorToFREDTagged :: OneConstructor -> Value
gOneConstructorToFREDTagged = genericToFRED optsTagSingleConstructors

gOneConstructorToEncodingTagged :: OneConstructor -> Encoding
gOneConstructorToEncodingTagged = genericToEncoding optsTagSingleConstructors

gOneConstructorParseFREDTagged :: Value -> Parser OneConstructor
gOneConstructorParseFREDTagged = genericParseFRED optsTagSingleConstructors

--------------------------------------------------------------------------------
-- Product2 encoders/decoders
--------------------------------------------------------------------------------

thProduct2ParseFRED :: Value -> Parser (Product2 Int Bool)
thProduct2ParseFRED = $(mkParseFRED defaultOptions ''Product2)

gProduct2ParseFRED :: Value -> Parser (Product2 Int Bool)
gProduct2ParseFRED = genericParseFRED defaultOptions
