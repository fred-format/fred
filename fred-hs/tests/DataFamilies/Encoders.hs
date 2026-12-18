{-# LANGUAGE CPP #-}
{-# LANGUAGE GADTs #-}
{-# LANGUAGE NoImplicitPrelude #-}
{-# LANGUAGE TemplateHaskell #-}

module DataFamilies.Encoders (module DataFamilies.Encoders) where

import Prelude.Compat

import Data.Fred.TH
import Data.Fred.Types
import DataFamilies.Types
import Options

--------------------------------------------------------------------------------
-- Nullary encoders/decoders
--------------------------------------------------------------------------------

thNullaryToFREDString :: Nullary Int -> Value
thNullaryToFREDString = $(mkToFRED defaultOptions 'C1)

thNullaryToEncodingString :: Nullary Int -> Encoding
thNullaryToEncodingString = $(mkToEncoding defaultOptions 'C2)

thNullaryParseFREDString :: Value -> Parser (Nullary Int)
thNullaryParseFREDString = $(mkParseFRED defaultOptions 'C3)


thNullaryToFRED2ElemArray :: Nullary Int -> Value
thNullaryToFRED2ElemArray = $(mkToFRED opts2ElemArray 'C1)

thNullaryToEncoding2ElemArray :: Nullary Int -> Encoding
thNullaryToEncoding2ElemArray = $(mkToEncoding opts2ElemArray 'C2)

thNullaryParseFRED2ElemArray :: Value -> Parser (Nullary Int)
thNullaryParseFRED2ElemArray = $(mkParseFRED opts2ElemArray 'C3)


thNullaryToFREDTaggedObject :: Nullary Int -> Value
thNullaryToFREDTaggedObject = $(mkToFRED optsTaggedObject 'C1)

thNullaryToEncodingTaggedObject :: Nullary Int -> Encoding
thNullaryToEncodingTaggedObject = $(mkToEncoding optsTaggedObject 'C2)

thNullaryParseFREDTaggedObject :: Value -> Parser (Nullary Int)
thNullaryParseFREDTaggedObject = $(mkParseFRED optsTaggedObject 'C3)


thNullaryToFREDObjectWithSingleField :: Nullary Int -> Value
thNullaryToFREDObjectWithSingleField =
  $(mkToFRED optsObjectWithSingleField 'C1)

thNullaryToEncodingObjectWithSingleField :: Nullary Int -> Encoding
thNullaryToEncodingObjectWithSingleField =
  $(mkToEncoding optsObjectWithSingleField 'C2)

thNullaryParseFREDObjectWithSingleField :: Value -> Parser (Nullary Int)
thNullaryParseFREDObjectWithSingleField = $(mkParseFRED optsObjectWithSingleField 'C3)


--------------------------------------------------------------------------------
-- SomeType encoders/decoders
--------------------------------------------------------------------------------

thSomeTypeToFRED2ElemArray :: SomeType c () Int -> Value
thSomeTypeToFRED2ElemArray = $(mkToFRED opts2ElemArray 'Nullary)

thSomeTypeToEncoding2ElemArray :: SomeType c () Int -> Encoding
thSomeTypeToEncoding2ElemArray = $(mkToEncoding opts2ElemArray 'Unary)

thSomeTypeParseFRED2ElemArray :: Value -> Parser (SomeType c () Int)
thSomeTypeParseFRED2ElemArray = $(mkParseFRED opts2ElemArray 'Product)


thSomeTypeToFREDTaggedObject :: SomeType c () Int -> Value
thSomeTypeToFREDTaggedObject = $(mkToFRED optsTaggedObject 'Record)

thSomeTypeToEncodingTaggedObject :: SomeType c () Int -> Encoding
thSomeTypeToEncodingTaggedObject = $(mkToEncoding optsTaggedObject 'Nullary)

thSomeTypeParseFREDTaggedObject :: Value -> Parser (SomeType c () Int)
thSomeTypeParseFREDTaggedObject = $(mkParseFRED optsTaggedObject 'Unary)


thSomeTypeToFREDObjectWithSingleField :: SomeType c () Int -> Value
thSomeTypeToFREDObjectWithSingleField =
  $(mkToFRED optsObjectWithSingleField 'Product)

thSomeTypeToEncodingObjectWithSingleField :: SomeType c () Int -> Encoding
thSomeTypeToEncodingObjectWithSingleField =
  $(mkToEncoding optsObjectWithSingleField 'Record)

thSomeTypeParseFREDObjectWithSingleField :: Value -> Parser (SomeType c () Int)
thSomeTypeParseFREDObjectWithSingleField =
  $(mkParseFRED optsObjectWithSingleField 'Nullary)


--------------------------------------------------------------------------------
-- Approx encoders/decoders
--------------------------------------------------------------------------------

thApproxToFREDUnwrap :: Approx String -> Value
thApproxToFREDUnwrap = $(mkToFRED optsUnwrapUnaryRecords 'Approx)

thApproxToEncodingUnwrap :: Approx String -> Encoding
thApproxToEncodingUnwrap = $(mkToEncoding optsUnwrapUnaryRecords 'Approx)

thApproxParseFREDUnwrap :: Value -> Parser (Approx String)
thApproxParseFREDUnwrap = $(mkParseFRED optsUnwrapUnaryRecords 'Approx)


thApproxToFREDDefault :: Approx String -> Value
thApproxToFREDDefault = $(mkToFRED defaultOptions 'Approx)

thApproxToEncodingDefault :: Approx String -> Encoding
thApproxToEncodingDefault = $(mkToEncoding defaultOptions 'Approx)

thApproxParseFREDDefault :: Value -> Parser (Approx String)
thApproxParseFREDDefault = $(mkParseFRED defaultOptions 'Approx)

--------------------------------------------------------------------------------
-- GADT encoders/decoders
--------------------------------------------------------------------------------

thGADTToFREDUnwrap :: GADT String -> Value
thGADTToFREDUnwrap = $(mkToFRED optsUnwrapUnaryRecords 'GADT)

thGADTToEncodingUnwrap :: GADT String -> Encoding
thGADTToEncodingUnwrap = $(mkToEncoding optsUnwrapUnaryRecords 'GADT)

thGADTParseFREDUnwrap :: Value -> Parser (GADT String)
thGADTParseFREDUnwrap = $(mkParseFRED optsUnwrapUnaryRecords 'GADT)


thGADTToFREDDefault :: GADT String -> Value
thGADTToFREDDefault = $(mkToFRED defaultOptions 'GADT)

thGADTToEncodingDefault :: GADT String -> Encoding
thGADTToEncodingDefault = $(mkToEncoding defaultOptions 'GADT)

thGADTParseFREDDefault :: Value -> Parser (GADT String)
thGADTParseFREDDefault = $(mkParseFRED defaultOptions 'GADT)

--------------------------------------------------------------------------------
-- Generic encoders/decoders
--------------------------------------------------------------------------------

-- Nullary

gNullaryToFREDString :: Nullary Int -> Value
gNullaryToFREDString = genericToFRED defaultOptions

gNullaryToEncodingString :: Nullary Int -> Encoding
gNullaryToEncodingString = genericToEncoding defaultOptions

gNullaryParseFREDString :: Value -> Parser (Nullary Int)
gNullaryParseFREDString = genericParseFRED defaultOptions


gNullaryToFRED2ElemArray :: Nullary Int -> Value
gNullaryToFRED2ElemArray = genericToFRED opts2ElemArray

gNullaryToEncoding2ElemArray :: Nullary Int -> Encoding
gNullaryToEncoding2ElemArray = genericToEncoding opts2ElemArray

gNullaryParseFRED2ElemArray :: Value -> Parser (Nullary Int)
gNullaryParseFRED2ElemArray = genericParseFRED opts2ElemArray


gNullaryToFREDTaggedObject :: Nullary Int -> Value
gNullaryToFREDTaggedObject = genericToFRED optsTaggedObject

gNullaryToEncodingTaggedObject :: Nullary Int -> Encoding
gNullaryToEncodingTaggedObject = genericToEncoding optsTaggedObject

gNullaryParseFREDTaggedObject :: Value -> Parser (Nullary Int)
gNullaryParseFREDTaggedObject = genericParseFRED optsTaggedObject


gNullaryToFREDObjectWithSingleField :: Nullary Int -> Value
gNullaryToFREDObjectWithSingleField = genericToFRED optsObjectWithSingleField

gNullaryToEncodingObjectWithSingleField :: Nullary Int -> Encoding
gNullaryToEncodingObjectWithSingleField = genericToEncoding optsObjectWithSingleField

gNullaryParseFREDObjectWithSingleField :: Value -> Parser (Nullary Int)
gNullaryParseFREDObjectWithSingleField = genericParseFRED optsObjectWithSingleField

-- SomeType

gSomeTypeToFRED2ElemArray :: SomeType c () Int -> Value
gSomeTypeToFRED2ElemArray = genericToFRED opts2ElemArray

gSomeTypeToEncoding2ElemArray :: SomeType c () Int -> Encoding
gSomeTypeToEncoding2ElemArray = genericToEncoding opts2ElemArray

gSomeTypeParseFRED2ElemArray :: Value -> Parser (SomeType c () Int)
gSomeTypeParseFRED2ElemArray = genericParseFRED opts2ElemArray


gSomeTypeToFREDTaggedObject :: SomeType c () Int -> Value
gSomeTypeToFREDTaggedObject = genericToFRED optsTaggedObject

gSomeTypeToEncodingTaggedObject :: SomeType c () Int -> Encoding
gSomeTypeToEncodingTaggedObject = genericToEncoding optsTaggedObject

gSomeTypeParseFREDTaggedObject :: Value -> Parser (SomeType c () Int)
gSomeTypeParseFREDTaggedObject = genericParseFRED optsTaggedObject


gSomeTypeToFREDObjectWithSingleField :: SomeType c () Int -> Value
gSomeTypeToFREDObjectWithSingleField = genericToFRED optsObjectWithSingleField

gSomeTypeToEncodingObjectWithSingleField :: SomeType c () Int -> Encoding
gSomeTypeToEncodingObjectWithSingleField = genericToEncoding optsObjectWithSingleField

gSomeTypeParseFREDObjectWithSingleField :: Value -> Parser (SomeType c () Int)
gSomeTypeParseFREDObjectWithSingleField = genericParseFRED optsObjectWithSingleField

-- Approx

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
