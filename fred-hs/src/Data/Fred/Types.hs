-- |
-- Module:      Data.Fred.Types
-- Copyright:   (c) 2011-2016 Bryan O'Sullivan
--              (c) 2011 MailRank, Inc.
-- License:     BSD3
-- Stability:   experimental
-- Portability: portable
--
-- Types for working with FRED data.

module Data.Fred.Types
    (
    -- * Core FRED types
      Value(..)
    , NonFinite(..)
    , Temporal(..)
    , isTagName
    , Key
    , Encoding
    , unsafeToEncoding
    , fromEncoding
    , Series
    , Array
    , emptyArray
    , isEmptyArray
    , Pair
    , Object
    , emptyObject
    -- * Convenience types and functions
    , DotNetTime(..)
    , typeMismatch
    , unexpected
    -- * Type conversion
    -- ** Parsing
    , Parser
    , Result(..)
    , FromFRED(..)
    , fromFRED
    , parse
    , parseEither
    , parseMaybe
    , parseFail
    -- ** Parser error handling
    , modifyFailure
    , prependFailure
    , parserThrowError
    , parserCatchError
    -- ** Parsing with paths
    , IResult (..)
    , ifromFRED
    , iparse
    , iparseEither
    -- ** Encoding
    , ToFRED(..)
    , KeyValue(..)
    , KeyValueOmit(..)

    -- ** Keys for maps
    , ToFREDKey(..)
    , ToFREDKeyFunction(..)
    , toFREDKeyText
    , toFREDKeyKey
    , contramapToFREDKeyFunction
    , FromFREDKey(..)
    , FromFREDKeyFunction(..)
    , fromFREDKeyCoerce
    , coerceFromFREDKeyFunction
    , mapFromFREDKeyFunction

    -- *** Generic keys
    , GToFREDKey()
    , genericToFREDKey
    , GFromFREDKey()
    , genericFromFREDKey

    -- ** Liftings to unary and binary type constructors
    , FromFRED1(..)
    , parseFRED1
    , omittedField1
    , FromFRED2(..)
    , parseFRED2
    , omittedField2
    , ToFRED1(..)
    , toFRED1
    , toEncoding1
    , omitField1
    , ToFRED2(..)
    , toFRED2
    , toEncoding2
    , omitField2

    -- ** Generic FRED classes
    , GFromFRED
    , FromArgs
    , GToFRED
    , GToEncoding
    , GToFRED'
    , ToArgs
    , Zero
    , One
    , genericToFRED
    , genericLiftToFRED
    , genericToEncoding
    , genericLiftToEncoding
    , genericParseFRED
    , genericLiftParseFRED

    -- * Inspecting @'Value's@
    , withObject
    , withText
    , withArray
    , withScientific
    , withBool
    , withBytes
    , withTag
    , untag
    , withEmbeddedFRED

    , pairs
    , foldable
    , (.:)
    , (.:?)
    , (.:!)
    , (.!=)
    , (.:?=)
    , (.:!=)
    , object
    , parseField
    , parseFieldMaybe
    , parseFieldMaybe'
    , parseFieldOmit
    , parseFieldOmit'
    , explicitParseField
    , explicitParseFieldMaybe
    , explicitParseFieldMaybe'
    , explicitParseFieldOmit
    , explicitParseFieldOmit'

    , listEncoding
    , listValue
    , listParser

    -- * Generic and TH encoding configuration
    , Options

    -- ** Options fields
    -- $optionsFields
    , fieldLabelModifier
    , constructorTagModifier
    , allNullaryToStringTag
    , omitNothingFields
    , allowOmittedFields
    , sumEncoding
    , unwrapUnaryRecords
    , tagSingleConstructors
    , rejectUnknownFields

    -- ** Options utilities
    , SumEncoding(..)
    , camelTo
    , camelTo2
    , defaultOptions
    , defaultTaggedObject

    -- ** Options for object keys
    , FREDKeyOptions
    , keyModifier
    , defaultFREDKeyOptions

    -- * Parsing exceptions
    , FredException (..)

    -- * Parsing context
    , (<?>)
    , JSONPath
    , JSONPathElement(..)
    , formatPath
    , formatRelativePath
    , formatError
    ) where

import Data.Fred.Encoding (Encoding, unsafeToEncoding, fromEncoding, Series, pairs)
import Data.Fred.Internal.Syntax (isTagName)
import Data.Fred.Types.Class
import Data.Fred.Types.Internal
import Data.Foldable (toList)

-- | Encode a 'Foldable' as a FRED array.
foldable :: (Foldable t, ToFRED a) => t a -> Encoding
foldable = toEncoding . toList
{-# INLINE foldable #-}

-- $optionsFields
-- The functions here are in fact record fields of the 'Options' type.
