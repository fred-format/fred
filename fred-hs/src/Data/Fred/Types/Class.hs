{-# LANGUAGE CPP #-}
{-# LANGUAGE ConstraintKinds #-}
{-# LANGUAGE FlexibleContexts #-}
{-# LANGUAGE FlexibleInstances #-}
{-# LANGUAGE GADTs #-}
{-# LANGUAGE MultiParamTypeClasses #-}
{-# LANGUAGE NoImplicitPrelude #-}
{-# LANGUAGE ScopedTypeVariables #-}

-- |
-- Module:      Data.Fred.Types.Class
-- Copyright:   (c) 2011-2016 Bryan O'Sullivan
--              (c) 2011 MailRank, Inc.
-- License:     BSD3
-- Maintainer:  Bryan O'Sullivan <bos@serpentine.com>
-- Stability:   experimental
-- Portability: portable
--
-- Types for working with JSON data.

module Data.Fred.Types.Class
    (
    -- * Core JSON classes
      FromFRED(..)
    , ToFRED(..)
    -- * Liftings to unary and binary type constructors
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
    -- * Generic JSON classes
    , GFromFRED(..)
    , FromArgs(..)
    , GToFRED
    , GToEncoding
    , GToFRED'
    , ToArgs(..)
    , Zero
    , One
    , genericToFRED
    , genericLiftToFRED
    , genericToEncoding
    , genericLiftToEncoding
    , genericParseFRED
    , genericLiftParseFRED
    -- * Classes and types for map keys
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
    -- ** Generic keys
    , GToFREDKey()
    , genericToFREDKey
    , GFromFREDKey()
    , genericFromFREDKey
    -- * Object key-value pairs
    , KeyValue(..)
    , KeyValueOmit(..)

    -- * List functions
    , listEncoding
    , listValue
    , listParser

      -- * Inspecting @'Value's@
    , withObject
    , withText
    , withArray
    , withScientific
    , withBool
    , withEmbeddedFRED

    -- * Functions
    , fromFRED
    , ifromFRED
    , typeMismatch
    , unexpected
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
    -- ** Operators
    , (.:)
    , (.:?)
    , (.:!)
    , (.!=)
    , (.:?=)
    , (.:!=)
    ) where


import Data.Fred.Types.FromFRED
import Data.Fred.Types.Generic (One, Zero)
import Data.Fred.Types.ToFRED
import Data.Fred.Types.Internal (Value)
import Data.Fred.Encoding (Encoding)

type GToFRED = GToFRED' Value
type GToEncoding = GToFRED' Encoding
