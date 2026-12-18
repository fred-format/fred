{-# LANGUAGE DataKinds #-}
{-# LANGUAGE DefaultSignatures #-}
{-# LANGUAGE DerivingVia #-}
{-# LANGUAGE FlexibleContexts #-}
{-# LANGUAGE FlexibleInstances #-}
{-# LANGUAGE GADTs #-}
{-# LANGUAGE InstanceSigs #-}
{-# LANGUAGE MultiParamTypeClasses #-}
{-# LANGUAGE OverloadedStrings #-}
{-# LANGUAGE PolyKinds #-}
{-# LANGUAGE RecordWildCards #-}
{-# LANGUAGE ScopedTypeVariables #-}
{-# LANGUAGE StandaloneDeriving #-}
{-# LANGUAGE TupleSections #-}
{-# LANGUAGE TypeApplications #-}
{-# LANGUAGE TypeOperators #-}
{-# LANGUAGE UndecidableInstances #-}
{-# LANGUAGE ViewPatterns #-}

-- TODO: Drop this when we remove support for Data.Attoparsec.Number
{-# OPTIONS_GHC -fno-warn-deprecations #-}

module Data.Fred.Types.FromFRED
    (
    -- * Core FRED classes
      FromFRED(..)
    -- * Liftings to unary and binary type constructors
    , FromFRED1(..)
    , parseFRED1
    , omittedField1
    , FromFRED2(..)
    , parseFRED2
    , omittedField2
    -- * Generic FRED classes
    , GFromFRED(..)
    , FromArgs(..)
    , genericParseFRED
    , genericLiftParseFRED
    -- * Classes and types for map keys
    , FromFREDKey(..)
    , FromFREDKeyFunction(..)
    , fromFREDKeyCoerce
    , coerceFromFREDKeyFunction
    , mapFromFREDKeyFunction

    , GFromFREDKey()
    , genericFromFREDKey

    -- * List functions
    , listParser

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
    , parseIndexedFRED
    -- ** Operators
    , (.:)
    , (.:?)
    , (.:!)
    , (.!=)
    , (.:?=)
    , (.:!=)
    -- * Internal
    , typeOf
    , untagEnum
    , parseOptionalFieldWith
    ) where

import Data.Fred.Internal.Prelude

import Control.Monad (zipWithM, guard)
import Data.Fred.Decoding.ByteString (bsToTokens)
import Data.Fred.Decoding.Conversion (unResult, toResultValue, bsSpace)
import Data.Fred.Internal.Functions (mapKey, mapKeyO)
import Data.Fred.Internal.Scientific
import Data.Fred.Types.Generic
import Data.Fred.Types.Internal
import Data.Fred.Types.Scalar (fromNonFinite)
import Data.Bits (unsafeShiftR)
import Data.ByteString (ByteString)
import Data.ByteString.Short (ShortByteString, toShort)
import Data.Char (isAlphaNum, isDigit)
import Data.Complex (Complex(..))
import Data.Fixed (Fixed, HasResolution (resolution), Nano)
import Data.Functor.Compose (Compose(..))
import Data.Functor.Identity (Identity(..))
import Data.Functor.Product (Product(..))
import Data.Functor.Sum (Sum(..))
import Data.Functor.These (These1 (..))
import Data.Hashable (Hashable(..))
import Data.Kind (Type)
import Data.List.NonEmpty (NonEmpty(..))
import Data.Ord (Down (..))
import Data.Ratio ((%), Ratio)
import Data.Scientific (base10Exponent)
import Data.Tagged (Tagged(..))
import Data.Text (pack, unpack)
import Data.These (These (..))
import Data.Time (Day, DiffTime, LocalTime (..), NominalDiffTime, TimeOfDay (..), UTCTime (..), ZonedTime (..), zonedTimeToUTC)
import Data.Time.Calendar (CalendarDiffDays (..), DayOfWeek (..))
import Data.Time.Calendar.Month (Month)
import Data.Time.Calendar.Quarter (Quarter, QuarterOfYear (..))
import Data.Time.LocalTime (CalendarDiffTime (..))
import Data.Time.Clock.System (SystemTime (..))
import Data.Time.Format (parseTimeM, defaultTimeLocale)
import Data.Traversable as Tr (sequence)
import Data.Tuple (Solo (..))
import Data.Type.Coercion (Coercion (..))
import Data.Version (Version (..))
import Foreign.Storable (Storable)
import Foreign.C.Types (CTime (..))
import GHC.Generics
import Unsafe.Coerce (unsafeCoerce)
import qualified Data.Fred.Parser.Time as Time
import qualified Data.Fred.Key as Key
import qualified Data.Fred.KeyMap as KM
import qualified Data.ByteString as BS
import qualified Data.ByteString.Lazy as L
import qualified Data.DList as DList
import qualified Data.DList.DNonEmpty as DNE
import qualified Data.Fix as F
import qualified Data.HashMap.Strict as H
import qualified Data.HashSet as HashSet
import qualified Data.IntMap as IntMap
import qualified Data.IntSet as IntSet
import qualified Data.Map as M
import qualified Data.Monoid as Monoid
import qualified Data.Scientific as Scientific
import qualified Data.Semigroup as Semigroup
import qualified Data.Sequence as Seq
import qualified Data.Set as Set
import qualified Data.Strict as S
import qualified Data.Text as T
import qualified Data.Text.Encoding as T
import qualified Data.Text.Lazy as LT
import qualified Data.Text.Short as ST
import qualified Data.Tree as Tree
import qualified Data.UUID.Types as UUID
import qualified Data.Vector as V
import qualified Data.Vector.Generic as VG
import qualified Data.Vector.Primitive as VP
import qualified Data.Vector.Storable as VS
import qualified Data.Vector.Unboxed as VU
import qualified Network.URI as URI

import qualified GHC.Exts as Exts
import qualified Data.Primitive.Array as PM
import qualified Data.Primitive.SmallArray as PM
import qualified Data.Primitive.Types as PM
import qualified Data.Primitive.PrimArray as PM


parseIndexedFRED :: (Value -> Parser a) -> Int -> Value -> Parser a
parseIndexedFRED p idx value = p value <?> Index idx

parseIndexedFREDPair :: (Value -> Parser a) -> (Value -> Parser b) -> Int -> Value -> Parser (a, b)
parseIndexedFREDPair keyParser valParser idx value = p value <?> Index idx
  where
    p = withArray "(k, v)" $ \ab ->
        let n = V.length ab
        in if n == 2
             then (,) <$> parseFREDElemAtIndex keyParser 0 ab
                      <*> parseFREDElemAtIndex valParser 1 ab
             else fail $ "cannot unpack array of length " ++
                         show n ++ " into a pair"

parseFREDElemAtIndex :: (Value -> Parser a) -> Int -> V.Vector Value -> Parser a
parseFREDElemAtIndex p idx ary = p (V.unsafeIndex ary idx) <?> Index idx

parseRealFloat :: RealFloat a => String -> Value -> Parser a
parseRealFloat name value = case untag value of
    Number s      -> pure $ Scientific.toRealFloat s
    NonFinite x   -> pure $ fromNonFinite x
    -- what aeson writes for them
    Null          -> pure (0/0)
    String "-inf" -> pure (negate 1/0)
    String "+inf" -> pure (1/0)
    v             -> prependContext name (unexpected v)

parseIntegralFromScientific :: forall a. Integral a => Scientific -> Parser a
parseIntegralFromScientific s =
    case Scientific.floatingOrInteger s :: Either Double a of
        Right x -> pure x
        Left _  -> fail $ "unexpected floating number " ++ show s

parseIntegral :: Integral a => String -> Value -> Parser a
parseIntegral name =
    prependContext name . withBoundedScientific' parseIntegralFromScientific

parseBoundedIntegralFromScientific :: (Bounded a, Integral a) => Scientific -> Parser a
parseBoundedIntegralFromScientific s = maybe
    (fail $ "value is either floating or will cause over or underflow " ++ show s)
    pure
    (Scientific.toBoundedInteger s)

parseBoundedIntegral :: (Bounded a, Integral a) => String -> Value -> Parser a
parseBoundedIntegral name =
    prependContext name . withScientific' parseBoundedIntegralFromScientific

parseScientificText :: Text -> Parser Scientific
parseScientificText = scanScientific
    (\sci rest -> if T.null rest then return sci else fail $ "Expecting end-of-input, got " ++ show (T.take 10 rest))
    fail

parseBoundedScientificTextTo :: (Scientific -> Parser a) -> String -> Text -> Parser a
parseBoundedScientificTextTo toResultType name t =
    prependContext name $
            parseScientificText t
        >>= rejectLargeExponent
        >>= toResultType
  where
    rejectLargeExponent :: Scientific -> Parser Scientific
    rejectLargeExponent s = withBoundedScientific' pure (Number s)

parseBoundedScientificText :: String -> Text -> Parser Scientific
parseBoundedScientificText = parseBoundedScientificTextTo pure

parseIntegralText :: Integral a => String -> Text -> Parser a
parseIntegralText = parseBoundedScientificTextTo parseIntegralFromScientific

parseBoundedIntegralText :: (Bounded a, Integral a) => String -> Text -> Parser a
parseBoundedIntegralText name t =
    prependContext name $
        parseScientificText t >>= parseBoundedIntegralFromScientific

parseOptionalFieldWith :: (Value -> Parser (Maybe a))
                       -> Object -> Key -> Parser (Maybe a)
parseOptionalFieldWith pj obj key =
    case KM.lookup key obj of
     Nothing -> pure Nothing
     Just v  -> pj v <?> Key key

-------------------------------------------------------------------------------
-- Generics
-------------------------------------------------------------------------------

-- | Class of generic representation types that can be converted from FRED.
class GFromFRED arity f where
    -- | This method (applied to 'defaultOptions') is used as the
    -- default generic implementation of 'parseFRED' (if the @arity@ is 'Zero')
    -- or 'liftParseFRED' (if the @arity@ is 'One').
    gParseFRED :: Options -> FromArgs arity a -> Value -> Parser (f a)

-- | A 'FromArgs' value either stores nothing (for 'FromFRED') or it stores the
-- three function arguments that decode occurrences of the type parameter (for
-- 'FromFRED1').
data FromArgs arity a where
    NoFromArgs :: FromArgs Zero a
    From1Args  :: Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> FromArgs One a

-- | A configurable generic FRED decoder. This function applied to
-- 'defaultOptions' is used as the default for 'parseFRED' when the
-- type is an instance of 'Generic'.
genericParseFRED :: (Generic a, GFromFRED Zero (Rep a))
                 => Options -> Value -> Parser a
genericParseFRED opts = fmap to . gParseFRED opts NoFromArgs

-- | A configurable generic FRED decoder. This function applied to
-- 'defaultOptions' is used as the default for 'liftParseFRED' when the
-- type is an instance of 'Generic1'.
genericLiftParseFRED :: (Generic1 f, GFromFRED One (Rep1 f))
                     => Options -> Maybe a -> (Value -> Parser a) -> (Value -> Parser [a])
                     -> Value -> Parser (f a)
genericLiftParseFRED opts o pj pjl = fmap to1 . gParseFRED opts (From1Args o pj pjl)

-------------------------------------------------------------------------------
-- Class
-------------------------------------------------------------------------------

-- | A type that can be converted from FRED, with the possibility of
-- failure.
--
-- In many cases, you can get the compiler to generate parsing code
-- for you (see below).  To begin, let's cover writing an instance by
-- hand.
--
-- There are various reasons a conversion could fail.  For example, an
-- 'Object' could be missing a required key, an 'Array' could be of
-- the wrong size, or a value could be of an incompatible type.
--
-- The basic ways to signal a failed conversion are as follows:
--
-- * 'fail' yields a custom error message: it is the recommended way of
-- reporting a failure;
--
-- * 'Control.Applicative.empty' (or 'Control.Monad.mzero') is uninformative:
-- use it when the error is meant to be caught by some @('<|>')@;
--
-- * 'typeMismatch' can be used to report a failure when the encountered value
-- is not of the expected FRED type; 'unexpected' is an appropriate alternative
-- when more than one type may be expected, or to keep the expected type
-- implicit.
--
-- 'prependFailure' (or 'modifyFailure') add more information to a parser's
-- error messages.
--
-- An example type and instance using 'typeMismatch' and 'prependFailure':
--
-- @
-- \-- Allow ourselves to write 'Text' literals.
-- {-\# LANGUAGE OverloadedStrings #-}
--
-- data Coord = Coord { x :: Double, y :: Double }
--
-- instance 'FromFRED' Coord where
--     'parseFRED' ('Object' v) = Coord
--         '<$>' v '.:' \"x\"
--         '<*>' v '.:' \"y\"
--
--     \-- We do not expect a non-'Object' value here.
--     \-- We could use 'Control.Applicative.empty' to fail, but 'typeMismatch'
--     \-- gives a much more informative error message.
--     'parseFRED' invalid    =
--         'prependFailure' "parsing Coord failed, "
--             ('typeMismatch' \"Object\" invalid)
-- @
--
-- For this common case of only being concerned with a single
-- type of FRED value, the functions 'withObject', 'withScientific', etc.
-- are provided. Their use is to be preferred when possible, since
-- they are more terse. Using 'withObject', we can rewrite the above instance
-- (assuming the same language extension and data type) as:
--
-- @
-- instance 'FromFRED' Coord where
--     'parseFRED' = 'withObject' \"Coord\" $ \\v -> Coord
--         '<$>' v '.:' \"x\"
--         '<*>' v '.:' \"y\"
-- @
--
-- Instead of manually writing your 'FromFRED' instance, there are two options
-- to do it automatically:
--
-- * "Data.Fred.TH" provides Template Haskell functions which will derive an
-- instance at compile time. The generated instance is optimized for your type
-- so it will probably be more efficient than the following option.
--
-- * The compiler can provide a default generic implementation for
-- 'parseFRED'.
--
-- To use the second, simply add a @deriving 'Generic'@ clause to your
-- datatype and declare a 'FromFRED' instance for your datatype without giving
-- a definition for 'parseFRED'.
--
-- For example, the previous example can be simplified to just:
--
-- @
-- {-\# LANGUAGE DeriveGeneric \#-}
--
-- import "GHC.Generics"
--
-- data Coord = Coord { x :: Double, y :: Double } deriving 'Generic'
--
-- instance 'FromFRED' Coord
-- @
--
-- or using the [DerivingVia extension](https://downloads.haskell.org/ghc/9.2.3/docs/html/users_guide/exts/deriving_via.html)
--
-- @
-- deriving via 'Generically' Coord instance 'FromFRED' Coord
-- @
--
-- The default implementation will be equivalent to
-- @parseFRED = 'genericParseFRED' 'defaultOptions'@; if you need different
-- options, you can customize the generic decoding by defining:
--
-- @
-- customOptions = 'defaultOptions'
--                 { 'fieldLabelModifier' = 'map' 'Data.Char.toUpper'
--                 }
--
-- instance 'FromFRED' Coord where
--     'parseFRED' = 'genericParseFRED' customOptions
-- @
class FromFRED a where
    parseFRED :: Value -> Parser a

    default parseFRED :: (Generic a, GFromFRED Zero (Rep a)) => Value -> Parser a
    parseFRED = genericParseFRED defaultOptions

    parseFREDList :: Value -> Parser [a]
    parseFREDList = withArray "[]" $ \a ->
          zipWithM (parseIndexedFRED parseFRED) [0..]
        . V.toList
        $ a

    -- | Default value for optional fields.
    -- Used by @('.:?=')@ operator, and Generics and TH deriving
    -- with @'allowOmittedFields' = True@ (default).
    omittedField :: Maybe a
    omittedField = Nothing

instance (Generic a, GFromFRED Zero (Rep a)) => FromFRED (Generically a) where
    parseFRED = coerce (genericParseFRED defaultOptions :: Value -> Parser a)

-------------------------------------------------------------------------------
--  Classes and types for map keys
-------------------------------------------------------------------------------

-- | Read the docs for 'ToFREDKey' first. This class is a conversion
--   in the opposite direction. If you have a newtype wrapper around 'Text',
--   the recommended way to define instances is with generalized newtype deriving:
--
--   > newtype SomeId = SomeId { getSomeId :: Text }
--   >   deriving (Eq,Ord,Hashable,FromFREDKey)
--
--   If you have a sum of nullary constructors, you may use the generic
--   implementation:
--
-- @
-- data Color = Red | Green | Blue
--   deriving Generic
--
-- instance 'FromFREDKey' Color where
--   'fromFREDKey' = 'genericFromFREDKey' 'defaultFREDKeyOptions'
-- @
class FromFREDKey a where
    -- | Strategy for parsing the key of a map-like container.
    fromFREDKey :: FromFREDKeyFunction a
    default fromFREDKey :: FromFRED a => FromFREDKeyFunction a
    fromFREDKey = FromFREDKeyValue parseFRED

    -- | This is similar in spirit to the 'readList' method of 'Read'.
    --   It makes it possible to give 'String' keys special treatment
    --   without using @OverlappingInstances@. End users should always
    --   be able to use the default implementation of this method.
    fromFREDKeyList :: FromFREDKeyFunction [a]
    default fromFREDKeyList :: FromFRED a => FromFREDKeyFunction [a]
    fromFREDKeyList = FromFREDKeyValue parseFRED

-- | This type is related to 'ToFREDKeyFunction'. If 'FromFREDKeyValue' is used in the
--   'FromFREDKey' instance, then 'ToFREDKeyValue' should be used in the 'ToFREDKey'
--   instance. The other three data constructors for this type all correspond to
--   'ToFREDKeyText'. Strictly speaking, 'FromFREDKeyTextParser' is more powerful than
--   'FromFREDKeyText', which is in turn more powerful than 'FromFREDKeyCoerce'.
--   For performance reasons, these exist as three options instead of one.
data FromFREDKeyFunction a where
    FromFREDKeyCoerce :: Coercible Text a => FromFREDKeyFunction a
      -- ^ uses 'coerce', we expect that 'Hashable' and 'Ord' instance are compatible.
    FromFREDKeyText :: !(Text -> a) -> FromFREDKeyFunction a
      -- ^ conversion from 'Text' that always succeeds
    FromFREDKeyTextParser :: !(Text -> Parser a) -> FromFREDKeyFunction a
      -- ^ conversion from 'Text' that may fail
    FromFREDKeyValue :: !(Value -> Parser a) -> FromFREDKeyFunction a
      -- ^ conversion for non-textual keys

-- | Only law abiding up to interpretation
instance Functor FromFREDKeyFunction where
    fmap h FromFREDKeyCoerce         = FromFREDKeyText (h . coerce)
    fmap h (FromFREDKeyText f)       = FromFREDKeyText (h . f)
    fmap h (FromFREDKeyTextParser f) = FromFREDKeyTextParser (fmap h . f)
    fmap h (FromFREDKeyValue f)      = FromFREDKeyValue (fmap h . f)

-- | Construct 'FromFREDKeyFunction' for types coercible from 'Text'. This
-- conversion is still unsafe, as 'Hashable', 'Eq', and 'Ord' instances of @a@ should be
-- compatible with 'Text' i.e. hash values should be equal for wrapped values as well.
-- This property will always be maintained if the 'Hashable', 'Eq', and 'Ord' instances
-- are derived with generalized newtype deriving.
--
-- On pre GHC 7.8 this is unconstrained function.
fromFREDKeyCoerce ::
    Coercible Text a =>
    FromFREDKeyFunction a
fromFREDKeyCoerce = FromFREDKeyCoerce

-- | Coerce the result of a 'FromFREDKeyFunction'.
--
-- __Warning__: This function is unsafe when the argument is
-- 'fromFREDKeyCoerce'. It can break internal invariants of maps.
-- See also the note on 'fromFREDKeyCoerce'.
coerceFromFREDKeyFunction ::
    Coercible a b =>
    FromFREDKeyFunction a -> FromFREDKeyFunction b
coerceFromFREDKeyFunction = coerce

-- | Same as 'fmap'. Provided for the consistency with 'ToFREDKeyFunction'.
mapFromFREDKeyFunction :: (a -> b) -> FromFREDKeyFunction a -> FromFREDKeyFunction b
mapFromFREDKeyFunction = fmap

-- | 'fromFREDKey' for 'Generic' types.
-- These types must be sums of nullary constructors, whose names will be used
-- as keys for FRED objects.
--
-- See also 'genericToFREDKey'.
--
-- === __Example__
--
-- @
-- data Color = Red | Green | Blue
--   deriving 'Generic'
--
-- instance 'FromFREDKey' Color where
--   'fromFREDKey' = 'genericFromFREDKey' 'defaultFREDKeyOptions'
-- @
genericFromFREDKey :: forall a. (Generic a, GFromFREDKey (Rep a))
             => FREDKeyOptions
             -> FromFREDKeyFunction a
genericFromFREDKey opts = FromFREDKeyTextParser $ \t ->
    case parseSumFromString (keyModifier opts) t of
        Nothing -> fail $
            "invalid key " ++ show t ++ ", expected one of " ++ show cnames
        Just k -> pure (to k)
  where
    cnames = unTagged2 (constructorTags (keyModifier opts) :: Tagged2 (Rep a) [String])

-- | The generic representations that 'genericFromFREDKey' accepts.
class    (ConstructorNames f, SumFromString f) => GFromFREDKey f where
instance (ConstructorNames f, SumFromString f) => GFromFREDKey f where

-------------------------------------------------------------------------------
-- Functions needed for documentation
-------------------------------------------------------------------------------

-- | The value inside the tags of a value, if it has any.
untag :: Value -> Value
untag v = case v of
    Tag _ _ x -> untagAll x
    _         -> v
{-# INLINE untag #-}

untagAll :: Value -> Value
untagAll (Tag _ _ x) = untagAll x
untagAll v           = v

-- | What an enumeration reads: the encoder writes a string, but @.Red@ is as
-- good as @\"Red\"@.
untagEnum :: Value -> Value
untagEnum (Tag name _ Null) = String name
untagEnum v                 = untag v

-- | Fail parsing due to a type mismatch, with a descriptive message.
--
-- The following wrappers should generally be preferred:
-- 'withObject', 'withArray', 'withText', 'withBool'.
--
-- ==== Error message example
--
-- > typeMismatch "Object" (String "oops")
-- > -- Error: "expected Object, but encountered String"
typeMismatch :: String -- ^ The name of the FRED type being parsed
                       -- (@\"Object\"@, @\"Array\"@, @\"String\"@, @\"Number\"@,
                       -- @\"Boolean\"@, or @\"Null\"@).
             -> Value  -- ^ The actual value encountered.
             -> Parser a
typeMismatch expected actual =
    fail $ "expected " ++ expected ++ ", but encountered " ++ typeOf actual

-- | Fail parsing due to a type mismatch, when the expected types are implicit.
--
-- ==== Error message example
--
-- > unexpected (String "oops")
-- > -- Error: "unexpected String"
unexpected :: Value -> Parser a
unexpected actual = fail $ "unexpected " ++ typeOf actual

-- | The type of a value, for error messages.
typeOf :: Value -> String
typeOf v = case v of
    Object _ -> "Object"
    Array _  -> "Array"
    String _ -> "String"
    Number _ -> "Number"
    Bool _   -> "Boolean"
    Null     -> "Null"
    NonFinite _ -> "non-finite Number"
    Temporal t -> case t of
        Date _           -> "Date"
        Time _           -> "Time"
        LocalDateTime _  -> "Date-Time without offset"
        OffsetDateTime _ -> "Date-Time with offset"
    Bytes _  -> "Bytes"
    Tag name _ _ -> "Tag " ++ show name

-------------------------------------------------------------------------------
-- Liftings of FromFRED and ToFRED to unary and binary type constructors
-------------------------------------------------------------------------------

-- | Lifting of the 'FromFRED' class to unary type constructors.
--
-- Instead of manually writing your 'FromFRED1' instance, there are two options
-- to do it automatically:
--
-- * "Data.Fred.TH" provides Template Haskell functions which will derive an
-- instance at compile time. The generated instance is optimized for your type
-- so it will probably be more efficient than the following option.
--
-- * The compiler can provide a default generic implementation for
-- 'liftParseFRED'.
--
-- To use the second, simply add a @deriving 'Generic1'@ clause to your
-- datatype and declare a 'FromFRED1' instance for your datatype without giving
-- a definition for 'liftParseFRED'.
--
-- For example:
--
-- @
-- {-\# LANGUAGE DeriveGeneric \#-}
--
-- import "GHC.Generics"
--
-- data Pair a b = Pair { pairFst :: a, pairSnd :: b } deriving 'Generic1'
--
-- instance 'FromFRED' a => 'FromFRED1' (Pair a)
-- @
--
-- or
--
-- @
-- deriving via 'Generically1' (Pair a) instance 'FromFRED1' (Pair a)
-- @
--
-- If the default implementation doesn't give exactly the results you want,
-- you can customize the generic decoding with only a tiny amount of
-- effort, using 'genericLiftParseFRED' with your preferred 'Options':
--
-- @
-- customOptions = 'defaultOptions'
--                 { 'fieldLabelModifier' = 'map' 'Data.Char.toUpper'
--                 }
--
-- instance 'FromFRED' a => 'FromFRED1' (Pair a) where
--     'liftParseFRED' = 'genericLiftParseFRED' customOptions
-- @
class FromFRED1 f where
    liftParseFRED :: Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser (f a)

    default liftParseFRED :: (Generic1 f, GFromFRED One (Rep1 f))
                          => Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser (f a)
    liftParseFRED = genericLiftParseFRED defaultOptions

    liftParseFREDList :: Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser [f a]
    liftParseFREDList o f g v = listParser (liftParseFRED o f g) v

    liftOmittedField :: Maybe a -> Maybe (f a)
    liftOmittedField _ = Nothing

instance (Generic1 f, GFromFRED One (Rep1 f)) => FromFRED1 (Generically1 f) where
    liftParseFRED :: forall a. Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser (Generically1 f a)
    liftParseFRED = coerce (genericLiftParseFRED defaultOptions :: Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser (f a))

-- | Lift the standard 'parseFRED' function through the type constructor.
parseFRED1 :: (FromFRED1 f, FromFRED a) => Value -> Parser (f a)
parseFRED1 = liftParseFRED omittedField parseFRED parseFREDList
{-# INLINE parseFRED1 #-}

-- | 'omittedField' for a type with a lifted instance.
omittedField1 :: (FromFRED1 f, FromFRED a) => Maybe (f a)
omittedField1 = liftOmittedField omittedField

-- | Lifting of the 'FromFRED' class to binary type constructors.
--
-- Instead of manually writing your 'FromFRED2' instance, "Data.Fred.TH"
-- provides Template Haskell functions which will derive an instance at compile time.

-- The compiler cannot provide a default generic implementation for 'liftParseFRED2',
-- unlike 'parseFRED' and 'liftParseFRED'.
class FromFRED2 f where
    liftParseFRED2
        :: Maybe a
        -> (Value -> Parser a)
        -> (Value -> Parser [a])
        -> Maybe b
        -> (Value -> Parser b)
        -> (Value -> Parser [b])
        -> Value -> Parser (f a b)
    liftParseFREDList2
        :: Maybe a
        -> (Value -> Parser a)
        -> (Value -> Parser [a])
        -> Maybe b
        -> (Value -> Parser b)
        -> (Value -> Parser [b])
        -> Value -> Parser [f a b]
    liftParseFREDList2 oa fa ga ob fb gb = withArray "[]" $ \vals ->
        fmap V.toList (V.mapM (liftParseFRED2 oa fa ga ob fb gb) vals)

    liftOmittedField2 :: Maybe a -> Maybe b -> Maybe (f a b)
    liftOmittedField2 _ _ = Nothing

-- | Lift the standard 'parseFRED' function through the type constructor.
parseFRED2 :: (FromFRED2 f, FromFRED a, FromFRED b) => Value -> Parser (f a b)
parseFRED2 = liftParseFRED2 omittedField parseFRED parseFREDList omittedField parseFRED parseFREDList
{-# INLINE parseFRED2 #-}

-- | 'omittedField' for a type with a lifted instance.
omittedField2 :: (FromFRED2 f, FromFRED a, FromFRED b) => Maybe (f a b)
omittedField2 = liftOmittedField2 omittedField omittedField

-------------------------------------------------------------------------------
-- List functions
-------------------------------------------------------------------------------

-- | Helper function to use with 'liftParseFRED'. See 'Data.Fred.ToFRED.listEncoding'.
listParser :: (Value -> Parser a) -> Value -> Parser [a]
listParser f value = case untag value of
    Array xs -> fmap V.toList (V.imapM (\i x -> f x <?> Index i) xs)
    v        -> typeMismatch "Array" v
{-# INLINE listParser #-}

-------------------------------------------------------------------------------
-- [] instances
-------------------------------------------------------------------------------

instance FromFRED1 [] where
    liftParseFRED _ _ p' = p'

instance (FromFRED a) => FromFRED [a] where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- Functions
-------------------------------------------------------------------------------

-- | Add context to a failure message, indicating the name of the structure
-- being parsed.
--
-- > prependContext "MyType" (fail "[error message]")
-- > -- Error: "parsing MyType failed, [error message]"
prependContext :: String -> Parser a -> Parser a
prependContext name = prependFailure ("parsing " ++ name ++ " failed, ")

-- | @'withObject' name f value@ applies @f@ to the 'Object' when @value@
-- is an 'Data.Fred.Object' and fails otherwise.
--
-- ==== Error message example
--
-- > withObject "MyType" f (String "oops")
-- > -- Error: "parsing MyType failed, expected Object, but encountered String"
withObject :: String -> (Object -> Parser a) -> Value -> Parser a
withObject name f value = case untag value of
    Object obj -> f obj
    v          -> prependContext name (typeMismatch "Object" v)

-- | @'withText' name f value@ applies @f@ to the 'Text' when @value@ is a
-- 'Data.Fred.String' and fails otherwise.
--
-- ==== Error message example
--
-- > withText "MyType" f Null
-- > -- Error: "parsing MyType failed, expected String, but encountered Null"
withText :: String -> (Text -> Parser a) -> Value -> Parser a
withText name f value = case untag value of
    String txt -> f txt
    v          -> prependContext name (typeMismatch "String" v)

-- | @'withArray' expected f value@ applies @f@ to the 'Array' when @value@ is
-- an 'Data.Fred.Array' and fails otherwise.
--
-- ==== Error message example
--
-- > withArray "MyType" f (String "oops")
-- > -- Error: "parsing MyType failed, expected Array, but encountered String"
withArray :: String -> (Array -> Parser a) -> Value -> Parser a
withArray name f value = case untag value of
    Array arr -> f arr
    v         -> prependContext name (typeMismatch "Array" v)

-- | @'withScientific' name f value@ applies @f@ to the 'Scientific' number
-- when @value@ is a 'Data.Fred.Number' and fails using 'typeMismatch'
-- otherwise.
--
-- /Warning/: If you are converting from a scientific to an unbounded
-- type such as 'Integer' you may want to add a restriction on the
-- size of the exponent (see 'withBoundedScientific') to prevent
-- malicious input from filling up the memory of the target system.
--
-- ==== Error message example
--
-- > withScientific "MyType" f (String "oops")
-- > -- Error: "parsing MyType failed, expected Number, but encountered String"
withScientific :: String -> (Scientific -> Parser a) -> Value -> Parser a
withScientific name f value = case untag value of
    Number scientific -> f scientific
    v                 -> prependContext name (typeMismatch "Number" v)

-- | A variant of 'withScientific' which doesn't use 'prependContext', so that
-- such context can be added separately in a way that also applies when the
-- continuation @f :: Scientific -> Parser a@ fails.
--
-- /Warning/: If you are converting from a scientific to an unbounded
-- type such as 'Integer' you may want to add a restriction on the
-- size of the exponent (see 'withBoundedScientific') to prevent
-- malicious input from filling up the memory of the target system.
--
-- ==== Error message examples
--
-- > withScientific' f (String "oops")
-- > -- Error: "unexpected String"
-- >
-- > prependContext "MyType" (withScientific' f (String "oops"))
-- > -- Error: "parsing MyType failed, unexpected String"
withScientific' :: (Scientific -> Parser a) -> Value -> Parser a
withScientific' f value = case untag value of
    Number n -> f n
    v        -> typeMismatch "Number" v

-- | @'withBoundedScientific' name f value@ applies @f@ to the 'Scientific' number
-- when @value@ is a 'Number' with exponent less than or equal to 1024.
withBoundedScientific :: String -> (Scientific -> Parser a) -> Value -> Parser a
withBoundedScientific name f v = withBoundedScientific_ (prependContext name) f v

-- | A variant of 'withBoundedScientific' which doesn't use 'prependContext',
-- so that such context can be added separately in a way that also applies
-- when the continuation @f :: Scientific -> Parser a@ fails.
withBoundedScientific' :: (Scientific -> Parser a) -> Value -> Parser a
withBoundedScientific' f v = withBoundedScientific_ id f v

-- | A variant of 'withBoundedScientific_' parameterized by a function to apply
-- to the 'Parser' in case of failure.
withBoundedScientific_ :: (Parser a -> Parser a) -> (Scientific -> Parser a) -> Value -> Parser a
withBoundedScientific_ whenFail f value = case untag value of
    Number scientific
        | exp10 > 1024  -> whenFail (fail (msg "greater than 1024"))
        | exp10 < -1024 -> whenFail (fail (msg "less than -1024"))
        | otherwise     -> f scientific
      where
        exp10 = base10Exponent scientific
        msg req = "found a number with exponent " ++ show exp10 ++ ", but it must not be " ++ req
    v -> whenFail (typeMismatch "Number" v)

-- | @'withBool' expected f value@ applies @f@ to the 'Bool' when @value@ is a
-- 'Boolean' and fails otherwise.
--
-- ==== Error message example
--
-- > withBool "MyType" f (String "oops")
-- > -- Error: "parsing MyType failed, expected Boolean, but encountered String"
withBool :: String -> (Bool -> Parser a) -> Value -> Parser a
withBool name f value = case untag value of
    Bool arr -> f arr
    v        -> prependContext name (typeMismatch "Boolean" v)

-- | @'withBytes' name f value@ applies @f@ to the bytes when @value@ is a
-- 'Data.Fred.Bytes' and fails otherwise.
withBytes :: String -> (ByteString -> Parser a) -> Value -> Parser a
withBytes name f value = case untag value of
    Bytes b -> f b
    v       -> prependContext name (typeMismatch "Bytes" v)

-- | @'withTag' name f value@ applies @f@ to the name, the metadata and the
-- value of the tag when @value@ is a 'Data.Fred.Tag' and fails otherwise. The
-- other functions of this kind ignore the tags of a value.
--
-- > parseFRED = withTag "Shape" $ \tag meta v -> case tag of
-- >   "circle" -> withObject "circle" (\o -> Circle <$> o .: "radius") v
-- >   "point"  -> Point <$> meta .:? "label"
-- >   _        -> fail ("unknown shape " ++ show tag)
withTag :: String -> (Text -> Object -> Value -> Parser a) -> Value -> Parser a
withTag _    f (Tag name meta v) = f name meta v
withTag name _ v                 = prependContext name (typeMismatch "Tag" v)

-- | Decode a nested FRED-encoded string.
withEmbeddedFRED :: String -> (Value -> Parser a) -> Value -> Parser a
withEmbeddedFRED name innerParser = withText name $ \txt ->
    either fail innerParser $ eitherDecode (T.encodeUtf8 txt)
  where
    eitherDecode bs = unResult (toResultValue (bsToTokens bs)) Left $ \v bs' ->
        if bsSpace bs' then Right v else Left "Trailing garbage"

-- | Convert a value from FRED, failing if the types do not match.
fromFRED :: (FromFRED a) => Value -> Result a
fromFRED = parse parseFRED

-- | Convert a value from FRED, failing if the types do not match.
ifromFRED :: (FromFRED a) => Value -> IResult a
ifromFRED = iparse parseFRED

-- | Retrieve the value associated with the given key of an 'Object'.
-- The result is 'empty' if the key is not present or the value cannot
-- be converted to the desired type.
--
-- This accessor is appropriate if the key and value /must/ be present
-- in an object for it to be valid.  If the key and value are
-- optional, use '.:?' instead.
(.:) :: (FromFRED a) => Object -> Key -> Parser a
(.:) = explicitParseField parseFRED

-- | Retrieve the value associated with the given key of an 'Object'. The
-- result is 'Nothing' if the key is not present or if its value is 'Null',
-- or 'empty' if the value cannot be converted to the desired type.
--
-- This accessor is most useful if the key and value can be absent
-- from an object without affecting its validity.  If the key and
-- value are mandatory, use '.:' instead.
(.:?) :: (FromFRED a) => Object -> Key -> Parser (Maybe a)
(.:?) = explicitParseFieldMaybe parseFRED

-- | Retrieve the value associated with the given key of an 'Object'.
-- The result is 'Nothing' if the key is not present or 'empty' if the
-- value cannot be converted to the desired type.
--
-- This differs from '.:?' by attempting to parse 'Null' the same as any
-- other FRED value, instead of interpreting it as 'Nothing'.
(.:!) :: (FromFRED a) => Object -> Key -> Parser (Maybe a)
(.:!) = explicitParseFieldMaybe' parseFRED

-- | Retrieve the value associated with the given key of an 'Object'.
-- If the key is not present or the field is @null@ and the 'omittedField' is @'Just' x@ for some @x@,
-- the result will be that @x@.
(.:?=) :: (FromFRED a) => Object -> Key -> Parser a
(.:?=) = explicitParseFieldOmit omittedField parseFRED

-- | Retrieve the value associated with the given key of an 'Object'.
-- If the key is not present and the 'omittedField' is @'Just' x@ for some @x@,
-- the result will be that @x@.
--
-- This differs from '.:?=' by attempting to parse 'Null' the same as any
-- other FRED value, instead of using 'omittedField' when it's 'Just'.
(.:!=) :: (FromFRED a) => Object -> Key -> Parser a
(.:!=) = explicitParseFieldOmit' omittedField parseFRED

-- | Function variant of '.:'.
parseField :: (FromFRED a) => Object -> Key -> Parser a
parseField = (.:)

-- | Function variant of '.:?'.
parseFieldMaybe :: (FromFRED a) => Object -> Key -> Parser (Maybe a)
parseFieldMaybe = (.:?)

-- | Function variant of '.:!'.
parseFieldMaybe' :: (FromFRED a) => Object -> Key -> Parser (Maybe a)
parseFieldMaybe' = (.:!)

-- | Function variant of '.:?='.
parseFieldOmit :: (FromFRED a) => Object -> Key -> Parser a
parseFieldOmit = (.:?=)

-- | Function variant of '.:!='.
parseFieldOmit' :: (FromFRED a) => Object -> Key -> Parser a
parseFieldOmit' = (.:!=)

-- | Variant of '.:' with explicit parser function.
--
-- E.g. @'explicitParseField' 'parseFRED1' :: ('FromFRED1' f, 'FromFRED' a) -> 'Object' -> 'Text' -> 'Parser' (f a)@
explicitParseField :: (Value -> Parser a) -> Object -> Key -> Parser a
explicitParseField p obj key = case KM.lookup key obj of
    Nothing -> fail $ "key " ++ show key ++ " not found"
    Just v  -> p v <?> Key key

-- | Variant of '.:?' with explicit parser function.
explicitParseFieldMaybe :: (Value -> Parser a) -> Object -> Key -> Parser (Maybe a)
explicitParseFieldMaybe p obj key = case KM.lookup key obj of
    Nothing -> pure Nothing
    Just v  -> liftParseFRED Nothing p (listParser p) v <?> Key key -- listParser isn't used by maybe instance.

-- | Variant of '.:!' with explicit parser function.
explicitParseFieldMaybe' :: (Value -> Parser a) -> Object -> Key -> Parser (Maybe a)
explicitParseFieldMaybe' p obj key = case KM.lookup key obj of
    Nothing -> pure Nothing
    Just v  -> Just <$> p v <?> Key key

-- | Variant of '.:?=' with explicit arguments.
explicitParseFieldOmit :: Maybe a -> (Value -> Parser a) -> Object -> Key -> Parser a
explicitParseFieldOmit Nothing    p obj key = explicitParseField p obj key
explicitParseFieldOmit (Just def) p obj key = explicitParseFieldMaybe p obj key .!= def

-- | Variant of '.:!=' with explicit arguments.
explicitParseFieldOmit' :: Maybe a -> (Value -> Parser a) -> Object -> Key -> Parser a
explicitParseFieldOmit' Nothing    p obj key = explicitParseField p obj key
explicitParseFieldOmit' (Just def) p obj key = explicitParseFieldMaybe' p obj key .!= def

-- | Helper for use in combination with '.:?' to provide default
-- values for optional FRED object fields.
--
-- This combinator is most useful if the key and value can be absent
-- from an object without affecting its validity and we know a default
-- value to assign in that case.  If the key and value are mandatory,
-- use '.:' instead.
--
-- Example usage:
--
-- @ v1 <- o '.:?' \"opt_field_with_dfl\" .!= \"default_val\"
-- v2 <- o '.:'  \"mandatory_field\"
-- v3 <- o '.:?' \"opt_field2\"
-- @
(.!=) :: Parser (Maybe a) -> a -> Parser a
pmval .!= val = fromMaybe val <$> pmval

--------------------------------------------------------------------------------
-- Generic parseFRED
-------------------------------------------------------------------------------

instance GFromFRED arity V1 where
    -- Whereof we cannot format, thereof we cannot parse:
    gParseFRED _ _ _ = fail "Attempted to parse empty type"
    {-# INLINE gParseFRED #-}


instance {-# OVERLAPPABLE #-} (GFromFRED arity a) => GFromFRED arity (M1 i c a) where
    -- Meta-information, which is not handled elsewhere, is just added to the
    -- parsed value:
    gParseFRED opts fargs = fmap M1 . gParseFRED opts fargs
    {-# INLINE gParseFRED #-}

-- Information for error messages

type TypeName = String
type ConName = String

-- | Add the name of the type being parsed to a parser's error messages.
contextType :: TypeName -> Parser a -> Parser a
contextType = prependContext

-- | Add the tagKey that will be looked up while building an ADT
-- | Produce the error equivalent to
-- | Left "Error in $: parsing T failed, expected an object with keys "tag" and
-- | "contents", where "tag" i-- |s associated to one of ["Foo", "Bar"],
-- | The parser returned error was: could not find key "tag"
contextTag :: Key -> [String] -> Parser a -> Parser a
contextTag tagKey cnames = prependFailure
  ("expected Object with key \"" ++ Key.toString tagKey ++ "\"" ++
  " containing one of " ++ show cnames ++ ", ")

-- | Add the name of the constructor being parsed to a parser's error messages.
contextCons :: ConName -> TypeName -> Parser a -> Parser a
contextCons cname tname = prependContext (showCons cname tname)

-- | Render a constructor as @\"MyType(MyConstructor)\"@.
showCons :: ConName -> TypeName -> String
showCons cname tname = tname ++ "(" ++ cname ++ ")"

--------------------------------------------------------------------------------

-- Parsing single fields

instance (FromFRED a) => GFromFRED arity (K1 i a) where
    -- Constant values are decoded using their FromFRED instance:
    gParseFRED _opts _ = fmap K1 . parseFRED
    {-# INLINE gParseFRED #-}

instance GFromFRED One Par1 where
    -- Direct occurrences of the last type parameter are decoded with the
    -- function passed in as an argument:
    gParseFRED _opts (From1Args _ pj _) = fmap Par1 . pj
    {-# INLINE gParseFRED #-}

instance (FromFRED1 f) => GFromFRED One (Rec1 f) where
    -- Recursive occurrences of the last type parameter are decoded using their
    -- FromFRED1 instance:
    gParseFRED _opts (From1Args o pj pjl) = fmap Rec1 . liftParseFRED o pj pjl
    {-# INLINE gParseFRED #-}

instance (FromFRED1 f, GFromFRED One g) => GFromFRED One (f :.: g) where
    -- If an occurrence of the last type parameter is nested inside two
    -- composed types, it is decoded by using the outermost type's FromFRED1
    -- instance to generically decode the innermost type:
    --
    -- Note: the ommitedField is not passed here.
    -- This might be related for :.: associated the wrong way in Generics Rep.
    gParseFRED opts fargs =
        let gpj = gParseFRED opts fargs
        in fmap Comp1 . liftParseFRED Nothing gpj (listParser gpj)
    {-# INLINE gParseFRED #-}

--------------------------------------------------------------------------------

instance (GFromFRED' arity a, Datatype d) => GFromFRED arity (D1 d a) where
    -- Meta-information, which is not handled elsewhere, is just added to the
    -- parsed value:
    gParseFRED opts fargs = fmap M1 . gParseFRED' (tname :* opts :* fargs)
      where
        tname = moduleName proxy ++ "." ++ datatypeName proxy
        proxy = undefined :: M1 _i d _f _p
    {-# INLINE gParseFRED #-}

-- | 'GFromFRED', after unwrapping the 'D1' constructor, now carrying the data
-- type's name.
class GFromFRED' arity f where
    gParseFRED' :: TypeName :* Options :* FromArgs arity a
                -> Value
                -> Parser (f a)

-- | No constructors.
instance GFromFRED' arity V1 where
    gParseFRED' _ _ = fail "Attempted to parse empty type"
    {-# INLINE gParseFRED' #-}

-- | Single constructor.
instance ( ConsFromFRED arity a
         , AllNullary         (C1 c a) allNullary
         , ParseSum     arity (C1 c a) allNullary
         , Constructor c
         ) => GFromFRED' arity (C1 c a) where
    -- The option 'tagSingleConstructors' determines whether to wrap
    -- a single-constructor type.
    gParseFRED' p@(_ :* opts :* _)
        | tagSingleConstructors opts
            = (unTagged :: Tagged allNullary (Parser (C1 c a p)) -> Parser (C1 c a p))
            . parseSum p
        | otherwise = fmap M1 . consParseFRED (cname :* p)
      where
        cname = conName (undefined :: M1 _i c _f _p)
    {-# INLINE gParseFRED' #-}

-- | Multiple constructors.
instance ( AllNullary          (a :+: b) allNullary
         , ParseSum      arity (a :+: b) allNullary
         ) => GFromFRED' arity (a :+: b) where
    -- If all constructors of a sum datatype are nullary and the
    -- 'allNullaryToStringTag' option is set they are expected to be
    -- encoded as strings.  This distinction is made by 'parseSum':
    gParseFRED' p =
        (unTagged :: Tagged allNullary (Parser ((a :+: b) _d)) ->
                                        Parser ((a :+: b) _d))
                   . parseSum p
    {-# INLINE gParseFRED' #-}

--------------------------------------------------------------------------------

class ParseSum arity f allNullary where
    parseSum :: TypeName :* Options :* FromArgs arity a
             -> Value
             -> Tagged allNullary (Parser (f a))

instance ( ConstructorNames        f
         , SumFromString           f
         , FromPair          arity f
         , FromTaggedObject  arity f
         , FromTag           arity f
         , FromUntaggedValue arity f
         ) => ParseSum       arity f True where
    parseSum p@(tname :* opts :* _)
        | allNullaryToStringTag opts = Tagged . parseAllNullarySum tname opts
        | otherwise                  = Tagged . parseNonAllNullarySum p
    {-# INLINE parseSum #-}

instance ( ConstructorNames        f
         , FromPair          arity f
         , FromTaggedObject  arity f
         , FromTag           arity f
         , FromUntaggedValue arity f
         ) => ParseSum       arity f False where
    parseSum p = Tagged . parseNonAllNullarySum p
    {-# INLINE parseSum #-}

--------------------------------------------------------------------------------

parseAllNullarySum :: (SumFromString f, ConstructorNames f)
                   => TypeName -> Options -> Value -> Parser (f a)
parseAllNullarySum tname opts =
    withText tname fromTag . if sumEncoding opts == TaggedValue then untagEnum else untag
  where
    fromTag tag = maybe (badTag tag) return $ parseSumFromString modifier tag
    badTag tag = failWithCTags tname modifier $ \cnames ->
        "expected one of the tags " ++ show cnames ++
        ", but found tag " ++ show tag
    modifier = constructorTagModifier opts

-- | Fail with an informative error message about a mismatched tag.
-- The error message is parameterized by the list of expected tags,
-- to be inferred from the result type of the parser.
failWithCTags
  :: forall f a t. ConstructorNames f
  => TypeName -> (String -> t) -> ([t] -> String) -> Parser (f a)
failWithCTags tname modifier f =
    contextType tname . fail $ f cnames
  where
    cnames = unTagged2 (constructorTags modifier :: Tagged2 f [t])

class SumFromString f where
    parseSumFromString :: (String -> String) -> Text -> Maybe (f a)

instance (SumFromString a, SumFromString b) => SumFromString (a :+: b) where
    parseSumFromString opts key = (L1 <$> parseSumFromString opts key) <|>
                                  (R1 <$> parseSumFromString opts key)
    {-# INLINE parseSumFromString #-}

instance (Constructor c) => SumFromString (C1 c U1) where
    parseSumFromString modifier key
        | key == name = Just $ M1 U1
        | otherwise   = Nothing
      where
        name = pack $ modifier $ conName (undefined :: M1 _i c _f _p)
    {-# INLINE parseSumFromString #-}

-- For genericFromFREDKey
instance SumFromString a => SumFromString (D1 d a) where
    parseSumFromString modifier key = M1 <$> parseSumFromString modifier key
    {-# INLINE parseSumFromString #-}

-- | List of all constructor tags.
constructorTags :: ConstructorNames a => (String -> t) -> Tagged2 a [t]
constructorTags modifier =
    fmap DList.toList (constructorNames' modifier)

-- | List of all constructor names of an ADT, after a given conversion
-- function. (Better inlining.)
class ConstructorNames a where
    constructorNames' :: (String -> t) -> Tagged2 a (DList.DList t)

instance (ConstructorNames a, ConstructorNames b) => ConstructorNames (a :+: b) where
    constructorNames' = liftA2 append constructorNames' constructorNames'
      where
        append
          :: Tagged2 a (DList.DList t)
          -> Tagged2 b (DList.DList t)
          -> Tagged2 (a :+: b) (DList.DList t)
        append (Tagged2 xs) (Tagged2 ys) = Tagged2 (DList.append xs ys)
    {-# INLINE constructorNames' #-}

instance Constructor c => ConstructorNames (C1 c a) where
    constructorNames' f = Tagged2 (pure (f cname))
      where
        cname = conName (undefined :: M1 _i c _f _p)
    {-# INLINE constructorNames' #-}

-- For genericFromFREDKey
instance ConstructorNames a => ConstructorNames (D1 d a) where
    constructorNames' = retag . constructorNames'
      where
        retag :: Tagged2 a u -> Tagged2 (D1 d a) u
        retag (Tagged2 x) = Tagged2 x
    {-# INLINE constructorNames' #-}

--------------------------------------------------------------------------------
parseNonAllNullarySum :: forall f c arity.
                         ( FromPair          arity f
                         , FromTaggedObject  arity f
                         , FromTag           arity f
                         , FromUntaggedValue arity f
                         , ConstructorNames        f
                         ) => TypeName :* Options :* FromArgs arity c
                           -> Value -> Parser (f c)
parseNonAllNullarySum p@(tname :* opts :* _) =
    case sumEncoding opts of
      TaggedValue -> \value -> case value of
          Tag tag _ v -> fromMaybe (badTag tag) $ parseFromTag (tag :* p) v
          _           -> failWith_ $ \cnames ->
              "expected a Tag with one of the names " ++ show cnames ++
              ", but encountered " ++ typeOf value
        where
          badTag tag = failWith_ $ \cnames ->
              "expected a Tag with one of the names " ++ show cnames ++
              ", but found " ++ show tag

      TaggedObject{..} ->
          withObject tname $ \obj -> do
              tag <- contextType tname . contextTag tagKey cnames_ $ obj .: tagKey
              fromMaybe (badTag tag <?> Key tagKey) $
                  parseFromTaggedObject (tag :* contentsFieldName :* p) obj
        where
          tagKey = Key.fromString tagFieldName
          badTag tag = failWith_ $ \cnames ->
              "expected tag field to be one of " ++ show cnames ++
              ", but found tag " ++ show tag
          cnames_ = unTagged2 (constructorTags (constructorTagModifier opts) :: Tagged2 f [String])

      ObjectWithSingleField ->
          withObject tname $ \obj -> case KM.toList obj of
              [(tag, v)] -> maybe (badTag tag) (<?> Key tag) $
                  parsePair (tag :* p) v
              _ -> contextType tname . fail $
                  "expected an Object with a single pair, but found " ++
                  show (KM.size obj) ++ " pairs"
        where
          badTag tag = failWith_ $ \cnames ->
              "expected an Object with a single pair where the tag is one of " ++
              show cnames ++ ", but found tag " ++ show tag

      TwoElemArray ->
          withArray tname $ \arr -> case V.length arr of
              2 | String tag <- untag (V.unsafeIndex arr 0) ->
                  maybe (badTag tag <?> Index 0) (<?> Index 1) $
                      parsePair (Key.fromText tag :* p) (V.unsafeIndex arr 1)
                | otherwise ->
                  contextType tname $
                      fail "tag element is not a String" <?> Index 0
              len -> contextType tname . fail $
                  "expected a 2-element Array, but encountered an Array of length " ++
                  show len
        where
          badTag tag = failWith_ $ \cnames ->
              "expected tag of the 2-element Array to be one of " ++
              show cnames ++ ", but found tag " ++ show tag

      UntaggedValue -> parseUntaggedValue p
  where
    failWith_ = failWithCTags tname (constructorTagModifier opts)

--------------------------------------------------------------------------------

class FromTag arity f where
    -- The first component of the parameter tuple is the name of the tag to
    -- match, and the value is the one inside the tag.
    parseFromTag :: Text :* TypeName :* Options :* FromArgs arity a
                 -> Value
                 -> Maybe (Parser (f a))

instance (FromTag arity a, FromTag arity b) => FromTag arity (a :+: b) where
    parseFromTag p v =
        (fmap L1 <$> parseFromTag p v) <|>
        (fmap R1 <$> parseFromTag p v)
    {-# INLINE parseFromTag #-}

instance (Constructor c, FromTagContents arity a) => FromTag arity (C1 c a) where
    parseFromTag (tag :* p@(_ :* opts :* _)) v
        | tag == tag' = Just $ M1 <$> parseTagContents (cname :* p) v
        | otherwise   = Nothing
      where
        tag' = pack $ constructorTagModifier opts cname
        cname = conName (undefined :: M1 _i c _a _p)
    {-# INLINE parseFromTag #-}

class FromTagContents arity f where
    parseTagContents :: ConName :* TypeName :* Options :* FromArgs arity a
                     -> Value -> Parser (f a)

instance {-# OVERLAPPING #-} FromTagContents arity U1 where
    parseTagContents (cname :* tname :* _) value = case untag value of
        Null -> pure U1
        v    -> contextCons cname tname $ typeMismatch "Null" v
    {-# INLINE parseTagContents #-}

instance ConsFromFRED arity f => FromTagContents arity f where
    parseTagContents = consParseFRED
    {-# INLINE parseTagContents #-}

--------------------------------------------------------------------------------

class FromTaggedObject arity f where
    -- The first two components of the parameter tuple are: the constructor tag
    -- to match against, and the contents field name.
    parseFromTaggedObject
        :: Text :* String :* TypeName :* Options :* FromArgs arity a
        -> Object
        -> Maybe (Parser (f a))

instance ( FromTaggedObject arity a, FromTaggedObject arity b) =>
    FromTaggedObject arity (a :+: b) where
        parseFromTaggedObject p obj =
            (fmap L1 <$> parseFromTaggedObject p obj) <|>
            (fmap R1 <$> parseFromTaggedObject p obj)
        {-# INLINE parseFromTaggedObject #-}

instance ( IsRecord                f isRecord
         , FromTaggedObject' arity f isRecord
         , Constructor c
         ) => FromTaggedObject arity (C1 c f) where
    parseFromTaggedObject (tag :* contentsFieldName :* p@(_ :* opts :* _))
        | tag == tag'
        = Just . fmap M1 .
            (unTagged :: Tagged isRecord (Parser (f a)) -> Parser (f a)) .
            parseFromTaggedObject' (contentsFieldName :* cname :* p)
        | otherwise = const Nothing
      where
        tag' = pack $ constructorTagModifier opts cname
        cname = conName (undefined :: M1 _i c _f _p)
    {-# INLINE parseFromTaggedObject #-}

--------------------------------------------------------------------------------

class FromTaggedObject' arity f isRecord where
    -- The first component of the parameter tuple is the contents field name.
    parseFromTaggedObject'
        :: String :* ConName :* TypeName :* Options :* FromArgs arity a
        -> Object -> Tagged isRecord (Parser (f a))

instance (RecordFromFRED arity f, FieldNames f) => FromTaggedObject' arity f True where
    -- Records are unpacked in the tagged object
    parseFromTaggedObject' (_ :* p) = Tagged . recordParseFRED (True :* p)
    {-# INLINE parseFromTaggedObject' #-}

instance (ConsFromFRED arity f) => FromTaggedObject' arity f False where
    -- Nonnullary nonrecords are encoded in the contents field
    parseFromTaggedObject' p obj = Tagged $ do
        contents <- contextCons cname tname (obj .: key)
        consParseFRED p' contents <?> Key key
      where
        key = Key.fromString contentsFieldName
        contentsFieldName :* p'@(cname :* tname :* _) = p
    {-# INLINE parseFromTaggedObject' #-}

instance {-# OVERLAPPING #-} FromTaggedObject' arity U1 False where
    -- Nullary constructors don't need a contents field
    parseFromTaggedObject' _ _ = Tagged (pure U1)
    {-# INLINE parseFromTaggedObject' #-}

--------------------------------------------------------------------------------

-- | Constructors need to be decoded differently depending on whether they're
-- a record or not. This distinction is made by 'ConsFromFRED'.
class ConsFromFRED arity f where
    consParseFRED
        :: ConName :* TypeName :* Options :* FromArgs arity a
        -> Value -> Parser (f a)

class ConsFromFRED' arity f isRecord where
    consParseFRED'
        :: ConName :* TypeName :* Options :* FromArgs arity a
        -> Value -> Tagged isRecord (Parser (f a))

instance ( IsRecord            f isRecord
         , ConsFromFRED' arity f isRecord
         ) => ConsFromFRED arity f where
    consParseFRED p =
      (unTagged :: Tagged isRecord (Parser (f a)) -> Parser (f a))
          . consParseFRED' p
    {-# INLINE consParseFRED #-}

instance {-# OVERLAPPING #-}
         ( GFromFRED arity a, RecordFromFRED arity (S1 s a)
         ) => ConsFromFRED' arity (S1 s a) True where
    consParseFRED' p@(cname :* tname :* opts :* fargs)
        | unwrapUnaryRecords opts = Tagged . fmap M1 . gParseFRED opts fargs
        | otherwise = Tagged . withObject (showCons cname tname) (recordParseFRED (False :* p))
    {-# INLINE consParseFRED' #-}

instance RecordFromFRED arity f => ConsFromFRED' arity f True where
    consParseFRED' p@(cname :* tname :* _) =
        Tagged . withObject (showCons cname tname) (recordParseFRED (False :* p))
    {-# INLINE consParseFRED' #-}

instance {-# OVERLAPPING #-}
         ConsFromFRED' arity U1 False where
    -- Empty constructors are expected to be encoded as an empty array:
    consParseFRED' (cname :* tname :* _) value =
        Tagged . contextCons cname tname $ case untag value of
            Array a | V.null a -> pure U1
                    | otherwise -> fail_ a
            v -> typeMismatch "Array" v
      where
        fail_ a = fail $
            "expected an empty Array, but encountered an Array of length " ++
            show (V.length a)
    {-# INLINE consParseFRED' #-}

instance {-# OVERLAPPING #-}
         GFromFRED arity f => ConsFromFRED' arity (S1 s f) False where
    consParseFRED' (_ :* _ :* opts :* fargs) =
        Tagged . fmap M1 . gParseFRED opts fargs
    {-# INLINE consParseFRED' #-}

instance (ProductFromFRED arity f, ProductSize f
         ) => ConsFromFRED' arity f False where
    consParseFRED' p = Tagged . productParseFRED0 p
    {-# INLINE consParseFRED' #-}

--------------------------------------------------------------------------------

class FieldNames f where
    fieldNames :: f a -> [String] -> [String]

instance (FieldNames a, FieldNames b) => FieldNames (a :*: b) where
    fieldNames _ =
      fieldNames (undefined :: a x) .
      fieldNames (undefined :: b y)
    {-# INLINE fieldNames #-}

instance (Selector s) => FieldNames (S1 s f) where
    fieldNames _ = (selName (undefined :: M1 _i s _f _p) :)
    {-# INLINE fieldNames #-}

class RecordFromFRED arity f where
    recordParseFRED
        :: Bool :* ConName :* TypeName :* Options :* FromArgs arity a
        -> Object -> Parser (f a)

instance ( FieldNames f
         , RecordFromFRED' arity f
         ) => RecordFromFRED arity f where
    recordParseFRED (fromTaggedSum :* p@(cname :* tname :* opts :* _)) =
        \obj -> checkUnknown obj >> recordParseFRED' p obj
        where
            knownFields :: KM.KeyMap ()
            knownFields = KM.fromList $ map ((,()) . Key.fromString) $
                [tagFieldName (sumEncoding opts) | fromTaggedSum] <>
                (fieldLabelModifier opts <$> fieldNames (undefined :: f a) [])

            checkUnknown =
                if not (rejectUnknownFields opts)
                then \_ -> return ()
                else \obj -> case KM.keys (KM.difference obj knownFields) of
                    [] -> return ()
                    unknownFields -> contextCons cname tname $
                        fail ("unknown fields: " ++ show unknownFields)
    {-# INLINE recordParseFRED #-}

class RecordFromFRED' arity f where
    recordParseFRED'
        :: ConName :* TypeName :* Options :* FromArgs arity a
        -> Object -> Parser (f a)

instance ( RecordFromFRED' arity a
         , RecordFromFRED' arity b
         ) => RecordFromFRED' arity (a :*: b) where
    recordParseFRED' p obj =
        (:*:) <$> recordParseFRED' p obj
              <*> recordParseFRED' p obj
    {-# INLINE recordParseFRED' #-}

instance {-# OVERLAPPABLE #-}
         RecordFromFRED' arity f => RecordFromFRED' arity (M1 i s f) where
    recordParseFRED' args obj = M1 <$> recordParseFRED' args obj
    {-# INLINE recordParseFRED' #-}

instance (Selector s, FromFRED a, Generic a, K1 i a ~ Rep a) =>
         RecordFromFRED' arity (S1 s (K1 i a)) where
    recordParseFRED' args@(_ :* _ :* opts :* _) obj =
      recordParseFREDImpl (guard (allowOmittedFields opts) >> fmap K1 omittedField) gParseFRED args obj
    {-# INLINE recordParseFRED' #-}

instance {-# OVERLAPPING #-}
         (Selector s, FromFRED a) =>
         RecordFromFRED' arity (S1 s (Rec0 a)) where
    recordParseFRED' args@(_ :* _ :* opts :* _) obj =
      recordParseFREDImpl (guard (allowOmittedFields opts) >> fmap K1 omittedField) gParseFRED args obj
    {-# INLINE recordParseFRED' #-}

instance {-# OVERLAPPING #-}
         (Selector s, GFromFRED One (Rec1 f), FromFRED1 f) =>
         RecordFromFRED' One (S1 s (Rec1 f)) where
    recordParseFRED' args@(_ :* _ :* opts :* From1Args o _ _) obj =
      recordParseFREDImpl (guard (allowOmittedFields opts) >> fmap Rec1 (liftOmittedField o)) gParseFRED args obj
    {-# INLINE recordParseFRED' #-}

instance {-# OVERLAPPING #-}
         (Selector s, GFromFRED One Par1) =>
         RecordFromFRED' One (S1 s Par1) where
    recordParseFRED' args@(_ :* _ :* opts :* From1Args o _ _) obj =
      recordParseFREDImpl (guard (allowOmittedFields opts) >> fmap Par1 o) gParseFRED args obj
    {-# INLINE recordParseFRED' #-}


recordParseFREDImpl :: forall s arity a f i
                     . (Selector s)
                    => Maybe (f a)
                    -> (Options -> FromArgs arity a -> Value -> Parser (f a))
                    -> (ConName :* TypeName :* Options :* FromArgs arity a)
                    -> Object -> Parser (M1 i s f a)
recordParseFREDImpl mdef parseVal (cname :* tname :* opts :* fargs) obj =
  handleMissingKey (M1 <$> mdef) $ do
    fv <- contextCons cname tname (obj .: label)
    M1 <$> parseVal opts fargs fv <?> Key label
  where
    handleMissingKey Nothing p = p
    handleMissingKey (Just def) p = if label `KM.member` obj then p else pure def

    label = Key.fromString $ fieldLabelModifier opts sname
    sname = selName (undefined :: M1 _i s _f _p)
{-# INLINE recordParseFREDImpl #-}

--------------------------------------------------------------------------------

productParseFRED0
    :: forall f arity a. (ProductFromFRED arity f, ProductSize f)
    => ConName :* TypeName :* Options :* FromArgs arity a
    -> Value -> Parser (f a)
    -- Products are expected to be encoded to an array. Here we check whether we
    -- got an array of the same size as the product, then parse each of the
    -- product's elements using productParseFRED:
productParseFRED0 p@(cname :* tname :* _ :* _) =
    withArray (showCons cname tname) $ \arr ->
        let lenArray = V.length arr
            lenProduct = (unTagged2 :: Tagged2 f Int -> Int)
                         productSize in
        if lenArray == lenProduct
        then productParseFRED p arr 0 lenProduct
        else contextCons cname tname $
             fail $ "expected an Array of length " ++ show lenProduct ++
                    ", but encountered an Array of length " ++ show lenArray

--

class ProductFromFRED arity f where
    productParseFRED :: ConName :* TypeName :* Options :* FromArgs arity a
                 -> Array -> Int -> Int
                 -> Parser (f a)

instance ( ProductFromFRED    arity a
         , ProductFromFRED    arity b
         ) => ProductFromFRED arity (a :*: b) where
    productParseFRED p arr ix len =
        (:*:) <$> productParseFRED p arr ix  lenL
              <*> productParseFRED p arr ixR lenR
        where
          lenL = len `unsafeShiftR` 1
          ixR  = ix + lenL
          lenR = len - lenL

instance (GFromFRED arity a) => ProductFromFRED arity (S1 s a) where
    productParseFRED (_ :* _ :* opts :* fargs) arr ix _ =
        M1 <$> gParseFRED opts fargs (V.unsafeIndex arr ix) <?> Index ix
    {-# INLINE productParseFRED #-}

--------------------------------------------------------------------------------

class FromPair arity f where
    -- The first component of the parameter tuple is the tag to match.
    parsePair :: Key :* TypeName :* Options :* FromArgs arity a
              -> Value
              -> Maybe (Parser (f a))

instance ( FromPair arity a
         , FromPair arity b
         ) => FromPair arity (a :+: b) where
    parsePair p pair =
        (fmap L1 <$> parsePair p pair) <|>
        (fmap R1 <$> parsePair p pair)
    {-# INLINE parsePair #-}

instance ( Constructor c
         , ConsFromFRED arity a
         ) => FromPair arity (C1 c a) where
    parsePair (tag :* p@(_ :* opts :* _)) v
        | tag == tag' = Just $ M1 <$> consParseFRED (cname :* p) v
        | otherwise   = Nothing
      where
        tag' = Key.fromString $ constructorTagModifier opts cname
        cname = conName (undefined :: M1 _i c _a _p)
    {-# INLINE parsePair #-}

--------------------------------------------------------------------------------

class FromUntaggedValue arity f where
    parseUntaggedValue :: TypeName :* Options :* FromArgs arity a
                       -> Value
                       -> Parser (f a)

instance
    ( FromUntaggedValue    arity a
    , FromUntaggedValue    arity b
    ) => FromUntaggedValue arity (a :+: b)
  where
    parseUntaggedValue p value =
        L1 <$> parseUntaggedValue p value <|>
        R1 <$> parseUntaggedValue p value
    {-# INLINE parseUntaggedValue #-}

instance {-# OVERLAPPABLE #-}
    ( ConsFromFRED arity a
    , Constructor c
    ) => FromUntaggedValue arity (C1 c a)
  where
    parseUntaggedValue p = fmap M1 . consParseFRED (cname :* p)
      where
        cname = conName (undefined :: M1 _i c _f _p)
    {-# INLINE parseUntaggedValue #-}

instance {-# OVERLAPPING #-}
    ( Constructor c )
    => FromUntaggedValue arity (C1 c U1)
  where
    parseUntaggedValue (tname :* opts :* _) value =
        contextCons cname tname $ case untag value of
            String tag
                | tag == tag' -> pure $ M1 U1
                | otherwise -> fail_ tag
            v -> typeMismatch "String" v
      where
        tag' = pack $ constructorTagModifier opts cname
        cname = conName (undefined :: M1 _i c _f _p)
        fail_ tag = fail $
          "expected tag " ++ show tag' ++ ", but found tag " ++ show tag
    {-# INLINE parseUntaggedValue #-}

-------------------------------------------------------------------------------
-- Instances
-------------------------------------------------------------------------------

-------------------------------------------------------------------------------
-- base
-------------------------------------------------------------------------------


instance FromFRED2 Const where
    liftParseFRED2 _ p _ _ _ _ = coerce p
    liftOmittedField2 o _ = coerce o

instance FromFRED a => FromFRED1 (Const a) where
    liftParseFRED _ _ _ = coerce (parseFRED @a)
    liftOmittedField _ = coerce (omittedField @a)

instance FromFRED a => FromFRED (Const a b) where
    parseFRED = coerce (parseFRED @a)
    omittedField = coerce (omittedField @a)

instance (FromFRED a, FromFREDKey a) => FromFREDKey (Const a b) where
    fromFREDKey = coerce (fromFREDKey @a)


-- | @null@ is 'Nothing'. So are @.None@, @.none@, @.Nothing@ and @.nothing@,
-- unless the type inside reads them. Any other tag without a value goes to the
-- type inside, so a misspelled constructor is an error.
instance FromFRED1 Maybe where
    liftParseFRED _ p _ a = case a of
        Null                      -> pure Nothing
        Tag{} | isNone a          -> (Just <$> p a) <|> pure Nothing
        _                         -> Just <$> p a
      where
        isNone (Tag n _ Null) = n `elem` ["None", "none", "Nothing", "nothing"]
        isNone (Tag _ _ v)    = isNone v
        isNone _              = False

    liftOmittedField _ = Just Nothing

instance (FromFRED a) => FromFRED (Maybe a) where
    parseFRED = parseFRED1
    omittedField = omittedField1

instance FromFRED2 Either where
    liftParseFRED2 _ pA _ _ pB _ (untag -> Object (KM.toList -> [(key, value)]))
        | key == left  = Left  <$> pA value <?> Key left
        | key == right = Right <$> pB value <?> Key right
      where
        left, right :: Key
        left  = "Left"
        right = "Right"

    liftParseFRED2 _ _ _ _ _ _ _ = fail $
        "expected an object with a single property " ++
        "where the property key should be either " ++
        "\"Left\" or \"Right\""

instance (FromFRED a) => FromFRED1 (Either a) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b) => FromFRED (Either a b) where
    parseFRED = parseFRED2

instance FromFRED Void where
    parseFRED _ = fail "Cannot parse Void"

instance FromFREDKey Void where
    fromFREDKey = FromFREDKeyTextParser $ \_ -> fail "Cannot parse Void"

instance FromFRED Bool where
    parseFRED value = case untag value of
        Bool b -> pure b
        v      -> typeMismatch "Bool" v

instance FromFREDKey Bool where
    fromFREDKey = FromFREDKeyTextParser $ \t -> case t of
        "true"  -> pure True
        "false" -> pure False
        _       -> fail $ "cannot parse key " ++ show t ++ " into Bool"

instance FromFRED Ordering where
  parseFRED = withText "Ordering" $ \s ->
    case s of
      "LT" -> return LT
      "EQ" -> return EQ
      "GT" -> return GT
      _ -> fail $ "parsing Ordering failed, unexpected " ++ show s ++
                  " (expected \"LT\", \"EQ\", or \"GT\")"

instance FromFRED () where
    parseFRED _ = pure ()
    omittedField = Just ()

instance FromFRED Char where
    parseFRED = withText "Char" parseChar

    parseFREDList value = case untag value of
        String s -> pure (T.unpack s)
        v        -> typeMismatch "String" v

parseChar :: Text -> Parser Char
parseChar t =
    if T.compareLength t 1 == EQ
      then pure $ T.head t
      else prependContext "Char" $ fail "expected a string of length 1"

instance FromFRED Double where
    parseFRED = parseRealFloat "Double"

instance FromFREDKey Double where
    fromFREDKey = FromFREDKeyTextParser $ \t -> case t of
        "NaN"   -> pure (0/0)
        "+inf"  -> pure (1/0)
        "-inf"  -> pure (negate 1/0)
        _       -> Scientific.toRealFloat <$> parseScientificText t

instance FromFRED Float where
    parseFRED = parseRealFloat "Float"

instance FromFREDKey Float where
    fromFREDKey = FromFREDKeyTextParser $ \t -> case t of
        "NaN"  -> pure (0/0)
        "+inf" -> pure (1/0)
        "-inf" -> pure (negate 1/0)
        _      -> Scientific.toRealFloat <$> parseScientificText t

instance (FromFRED a, Integral a) => FromFRED (Ratio a) where
    parseFRED value = case untag value of
        n@(Number _) -> withBoundedScientific "Ratio" (($!) pure . realToFrac) n
        o            -> objParser o
      where
        objParser = withObject "Rational" $ \obj -> do
            numerator <- obj .: "numerator"
            denominator <- obj .: "denominator"
            if denominator == 0
            then fail "Ratio denominator was 0"
            else pure $ numerator % denominator

-- | A complex number @x+iy@ is encoded as an array @[x, y]@.
instance FromFRED a => FromFRED (Complex a) where
    parseFRED = withArray "Complex" $ \c ->
        let n = V.length c
        in if n == 2
           then (:+) <$> parseFREDElemAtIndex parseFRED 0 c
                     <*> parseFREDElemAtIndex parseFRED 1 c
           else fail $ "cannot unpack array of length " ++ show n ++ "into a Complex"

-- | This instance includes a bounds check to prevent maliciously
-- large inputs to fill up the memory of the target system. You can
-- newtype 'Scientific' and provide your own instance using
-- 'withScientific' if you want to allow larger inputs.
instance HasResolution a => FromFRED (Fixed a) where
    parseFRED = prependContext "Fixed" . withBoundedScientific' (pure . realToFrac)

-- |
instance HasResolution a => FromFREDKey (Fixed a) where
  fromFREDKey = FromFREDKeyTextParser $ \t ->
      realToFrac <$> parseBoundedScientificText "Fixed" t

instance FromFRED Int where
    parseFRED = parseBoundedIntegral "Int"

instance FromFREDKey Int where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Int"

-- | This instance includes a bounds check to prevent maliciously
-- large inputs to fill up the memory of the target system. You can
-- newtype 'Scientific' and provide your own instance using
-- 'withScientific' if you want to allow larger inputs.
instance FromFRED Integer where
    parseFRED = parseIntegral "Integer"

instance FromFREDKey Integer where
    fromFREDKey = FromFREDKeyTextParser $ parseIntegralText "Integer"

instance FromFRED Natural where
    parseFRED value = do
        integer <- parseIntegral "Natural" value
        parseNatural integer

instance FromFREDKey Natural where
    fromFREDKey = FromFREDKeyTextParser $ \text -> do
        integer <- parseIntegralText "Natural" text
        parseNatural integer

parseNatural :: Integer -> Parser Natural
parseNatural integer =
    if integer < 0 then
        fail $ "parsing Natural failed, unexpected negative number " <> show integer
    else
        pure $ fromIntegral integer

instance FromFRED Int8 where
    parseFRED = parseBoundedIntegral "Int8"

instance FromFREDKey Int8 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Int8"

instance FromFRED Int16 where
    parseFRED = parseBoundedIntegral "Int16"

instance FromFREDKey Int16 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Int16"

instance FromFRED Int32 where
    parseFRED = parseBoundedIntegral "Int32"

instance FromFREDKey Int32 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Int32"

instance FromFRED Int64 where
    parseFRED = parseBoundedIntegral "Int64"

instance FromFREDKey Int64 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Int64"

instance FromFRED Word where
    parseFRED = parseBoundedIntegral "Word"

instance FromFREDKey Word where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Word"

instance FromFRED Word8 where
    parseFRED = parseBoundedIntegral "Word8"

instance FromFREDKey Word8 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Word8"

instance FromFRED Word16 where
    parseFRED = parseBoundedIntegral "Word16"

instance FromFREDKey Word16 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Word16"

instance FromFRED Word32 where
    parseFRED = parseBoundedIntegral "Word32"

instance FromFREDKey Word32 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Word32"

instance FromFRED Word64 where
    parseFRED = parseBoundedIntegral "Word64"

instance FromFREDKey Word64 where
    fromFREDKey = FromFREDKeyTextParser $ parseBoundedIntegralText "Word64"

instance FromFRED CTime where
    parseFRED = fmap CTime . parseFRED

instance FromFRED Text where
    parseFRED = withText "Text" pure

instance FromFREDKey Text where
    fromFREDKey = fromFREDKeyCoerce


instance FromFRED LT.Text where
    parseFRED = withText "Lazy Text" $ pure . LT.fromStrict

instance FromFREDKey LT.Text where
    fromFREDKey = FromFREDKeyText LT.fromStrict

instance FromFRED ST.ShortText where
    parseFRED = withText "ShortText" $ pure . ST.fromText

instance FromFREDKey ST.ShortText where
    fromFREDKey = FromFREDKeyText ST.fromText


instance FromFRED Version where
    parseFRED = withText "Version" parseVersionText

instance FromFREDKey Version where
    fromFREDKey = FromFREDKeyTextParser parseVersionText

-- | Accepts the same strings as 'Data.Version.parseVersion', which takes
-- quadratic time in the length of the input (#1198).
parseVersionText :: Text -> Parser Version
parseVersionText t = case T.splitOn "-" t of
    branch : tags
      | Just ns <- traverse number (T.splitOn "." branch)
      , all isTag tags
      -> return (Version ns (map unpack tags))
    _ -> fail "parsing Version failed"
  where
    number s
      | not (T.null s) && T.all isDigit s = Just (read (unpack s))
      | otherwise = Nothing
    isTag s = not (T.null s) && T.all isAlphaNum s

-------------------------------------------------------------------------------
-- semigroups NonEmpty
-------------------------------------------------------------------------------

instance FromFRED1 NonEmpty where
    liftParseFRED _ p _ = withArray "NonEmpty" $
        (>>= ne) . Tr.sequence . zipWith (parseIndexedFRED p) [0..] . V.toList
      where
        ne []     = fail "parsing NonEmpty failed, unexpected empty list"
        ne (x:xs) = pure (x :| xs)

instance (FromFRED a) => FromFRED (NonEmpty a) where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- scientific
-------------------------------------------------------------------------------

instance FromFRED Scientific where
    parseFRED = withScientific "Scientific" pure

-------------------------------------------------------------------------------
-- DList
-------------------------------------------------------------------------------

instance FromFRED1 DList.DList where
    liftParseFRED _ p _ = withArray "DList" $
      fmap DList.fromList .
      Tr.sequence . zipWith (parseIndexedFRED p) [0..] . V.toList

instance (FromFRED a) => FromFRED (DList.DList a) where
    parseFRED = parseFRED1

instance FromFRED1 DNE.DNonEmpty where
    liftParseFRED _ p _ = withArray "DNonEmpty" $
        (>>= ne) . Tr.sequence . zipWith (parseIndexedFRED p) [0..] . V.toList
      where
        ne []     = fail "parsing DNonEmpty failed, unexpected empty list"
        ne (x:xs) = pure (DNE.fromNonEmpty (x :| xs))

instance (FromFRED a) => FromFRED (DNE.DNonEmpty a) where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- OneTuple
-------------------------------------------------------------------------------

instance FromFRED1 Solo where
    liftParseFRED _ p _ a = Solo <$> p a
    liftParseFREDList _ _ p a = fmap Solo <$> p a

instance (FromFRED a) => FromFRED (Solo a) where
    parseFRED = parseFRED1
    parseFREDList = liftParseFREDList omittedField parseFRED parseFREDList

instance (FromFREDKey a) => FromFREDKey (Solo a) where
    fromFREDKey     = fmap Solo fromFREDKey
    fromFREDKeyList = fmap (map Solo) fromFREDKeyList

-------------------------------------------------------------------------------
-- transformers - Functors
-------------------------------------------------------------------------------

instance FromFRED1 Identity where
    liftParseFRED _ p _ a = coerce (p a)
    liftParseFREDList _ _ p a = coerce (p a)
    liftOmittedField = coerce

deriving via (a :: Type) instance FromFRED a => FromFRED (Identity a)

instance (FromFREDKey a) => FromFREDKey (Identity a) where
    fromFREDKey = coerceFromFREDKeyFunction (fromFREDKey :: FromFREDKeyFunction a)
    fromFREDKeyList = coerceFromFREDKeyFunction (fromFREDKeyList :: FromFREDKeyFunction [a])


instance (FromFRED1 f, FromFRED1 g) => FromFRED1 (Compose f g) where
    liftParseFRED o p pl a = coerce (liftParseFRED @f (liftOmittedField o) g gl a)
      where
        g  = liftParseFRED @g o p pl
        gl = liftParseFREDList @g o p pl

    liftParseFREDList o p pl a = coerce (liftParseFREDList @f (liftOmittedField o) g gl a)
      where
        g  = liftParseFRED @g o p pl
        gl = liftParseFREDList @g o p pl

instance (FromFRED1 f, FromFRED1 g, FromFRED a) => FromFRED (Compose f g a) where
    parseFRED = parseFRED1

    parseFREDList = liftParseFREDList omittedField parseFRED parseFREDList

instance (FromFRED1 f, FromFRED1 g) => FromFRED1 (Product f g) where
    liftParseFRED o p pl a = uncurry Pair <$> liftParseFRED2 ox px pxl oy py pyl a
      where
        ox  = liftOmittedField o
        px  = liftParseFRED o p pl
        pxl = liftParseFREDList o p pl
        oy  = liftOmittedField o
        py  = liftParseFRED o p pl
        pyl = liftParseFREDList o p pl

instance (FromFRED1 f, FromFRED1 g, FromFRED a) => FromFRED (Product f g a) where
    parseFRED = parseFRED1


instance (FromFRED1 f, FromFRED1 g) => FromFRED1 (Sum f g) where
    liftParseFRED o p pl (untag -> Object (KM.toList -> [(key, value)]))
        | key == inl = InL <$> liftParseFRED o p pl value <?> Key inl
        | key == inr = InR <$> liftParseFRED o p pl value <?> Key inr
      where
        inl, inr :: Key
        inl = "InL"
        inr = "InR"

    liftParseFRED _ _ _ _ = fail $
        "parsing Sum failed, expected an object with a single property " ++
        "where the property key should be either " ++
        "\"InL\" or \"InR\""

instance (FromFRED1 f, FromFRED1 g, FromFRED a) => FromFRED (Sum f g a) where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- containers
-------------------------------------------------------------------------------

instance FromFRED1 Seq.Seq where
    liftParseFRED _ p _ = withArray "Seq" $
      fmap Seq.fromList .
      Tr.sequence . zipWith (parseIndexedFRED p) [0..] . V.toList

instance (FromFRED a) => FromFRED (Seq.Seq a) where
    parseFRED = parseFRED1


instance (Ord a, FromFRED a) => FromFRED (Set.Set a) where
    parseFRED = fmap Set.fromList . parseFRED


instance FromFRED IntSet.IntSet where
    parseFRED = fmap IntSet.fromList . parseFRED


instance FromFRED1 IntMap.IntMap where
    liftParseFRED o p pl = fmap IntMap.fromList . liftParseFRED o' p' pl'
      where
        o'  = liftOmittedField o
        p'  = liftParseFRED o p pl
        pl' = liftParseFREDList o p pl

instance FromFRED a => FromFRED (IntMap.IntMap a) where
    parseFRED = fmap IntMap.fromList . parseFRED


instance (FromFREDKey k, Ord k) => FromFRED1 (M.Map k) where
    liftParseFRED :: forall a. Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser (M.Map k a)
    liftParseFRED _ p _ = case fromFREDKey of
        FromFREDKeyCoerce -> withObject "Map ~Text" $ case Key.coercionToText of
            Nothing       -> text coerce
            Just Coercion -> case KM.coercionToMap of
                Nothing       -> text coerce
                Just Coercion -> uc . M.traverseWithKey (\k v -> p v <?> Key k) . KM.toMap
        FromFREDKeyText f -> withObject "Map" (text f)
        FromFREDKeyTextParser f -> withObject "Map" $
            KM.foldrWithKey
                (\k v m -> M.insert <$> f (Key.toText k) <?> Key k <*> p v <?> Key k <*> m)
                (pure M.empty)
        FromFREDKeyValue f -> withArray "Map" $ \arr ->
            fmap M.fromList . Tr.sequence .
                zipWith (parseIndexedFREDPair f p) [0..] . V.toList $ arr
      where
        uc :: Coercible Key k => Parser (M.Map Key a) -> Parser (M.Map k a)
        uc = unsafeCoerce

        text f = case KM.coercionToMap of
            Nothing       -> basic f
            Just Coercion -> fmap (mapKeyO (f . Key.toText)) . M.traverseWithKey (\k v -> p v <?> Key k) . KM.toMap
        {-# INLINE text #-}

        basic f = fmap (KM.foldrWithKey (M.insert . f . Key.toText) M.empty) . KM.traverseWithKey (\k v -> p v <?> Key k)
        {-# INLINE basic #-}

instance (FromFREDKey k, Ord k, FromFRED v) => FromFRED (M.Map k v) where
    parseFRED = parseFRED1


instance FromFRED1 Tree.Tree where
    liftParseFRED o p pl = go
      where
        go v = uncurry Tree.Node <$> liftParseFRED2 o p pl o' p' pl' v

        o' = Nothing
        p' = liftParseFRED Nothing go (listParser go)
        pl'= liftParseFREDList Nothing go (listParser go)

instance (FromFRED v) => FromFRED (Tree.Tree v) where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- uuid
-------------------------------------------------------------------------------

instance FromFRED UUID.UUID where
    parseFRED = withText "UUID" $
        maybe (fail "invalid UUID") pure . UUID.fromText

instance FromFREDKey UUID.UUID where
    fromFREDKey = FromFREDKeyTextParser $
        maybe (fail "invalid UUID") pure . UUID.fromText

-------------------------------------------------------------------------------
-- vector
-------------------------------------------------------------------------------

instance FromFRED1 Vector where
    liftParseFRED _ p _ = withArray "Vector" $
        V.mapM (uncurry $ parseIndexedFRED p) . V.indexed

instance (FromFRED a) => FromFRED (Vector a) where
    parseFRED = parseFRED1


vectorParseFRED :: (FromFRED a, VG.Vector w a) => String -> Value -> Parser (w a)
vectorParseFRED s = withArray s $ fmap V.convert . V.mapM (uncurry $ parseIndexedFRED parseFRED) . V.indexed

instance (Storable a, FromFRED a) => FromFRED (VS.Vector a) where
    parseFRED = vectorParseFRED "Data.Vector.Storable.Vector"

instance (VP.Prim a, FromFRED a) => FromFRED (VP.Vector a) where
    parseFRED = vectorParseFRED "Data.Vector.Primitive.Vector"

instance (VG.Vector VU.Vector a, FromFRED a) => FromFRED (VU.Vector a) where
    parseFRED = vectorParseFRED "Data.Vector.Unboxed.Vector"

-------------------------------------------------------------------------------
-- unordered-containers
-------------------------------------------------------------------------------

instance (Eq a, Hashable a, FromFRED a) => FromFRED (HashSet.HashSet a) where
    parseFRED = fmap HashSet.fromList . parseFRED


instance (FromFREDKey k, Eq k, Hashable k) => FromFRED1 (H.HashMap k) where
    liftParseFRED :: forall a. Maybe a -> (Value -> Parser a) -> (Value -> Parser [a]) -> Value -> Parser (H.HashMap k a)
    liftParseFRED _ p _ = case fromFREDKey of
        FromFREDKeyCoerce -> withObject "HashMap ~Text" $ case Key.coercionToText of
            Nothing       -> text coerce
            Just Coercion -> case KM.coercionToHashMap of
                Nothing       -> text coerce
                Just Coercion -> uc . H.traverseWithKey (\k v -> p v <?> Key k) . KM.toHashMap
        FromFREDKeyText f -> withObject "HashMap" (text f)
        FromFREDKeyTextParser f -> withObject "HashMap" $
            KM.foldrWithKey
                (\k v m -> H.insert <$> f (Key.toText k) <?> Key k <*> p v <?> Key k <*> m)
                (pure H.empty)
        FromFREDKeyValue f -> withArray "Map" $ \arr ->
            fmap H.fromList . Tr.sequence .
                zipWith (parseIndexedFREDPair f p) [0..] . V.toList $ arr
      where
        uc :: Coercible Key k => Parser (H.HashMap Key a) -> Parser (H.HashMap k a)
        uc = unsafeCoerce

        text f = case KM.coercionToHashMap of
            Nothing       -> basic f
            Just Coercion -> fmap (mapKey (f . Key.toText)) . H.traverseWithKey (\k v -> p v <?> Key k) . KM.toHashMap
        {-# INLINE text #-}

        basic f = fmap (KM.foldrWithKey (H.insert . f . Key.toText) H.empty) . KM.traverseWithKey (\k v -> p v <?> Key k)
        {-# INLINE basic #-}

instance (FromFRED v, FromFREDKey k, Eq k, Hashable k) => FromFRED (H.HashMap k v) where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- aeson
-------------------------------------------------------------------------------

instance FromFRED Key where
    parseFRED = withText "Key" (pure . Key.fromText)

instance FromFREDKey Key where
    fromFREDKey = case oldGHC Key.coercionToText of
        Just Coercion -> FromFREDKeyCoerce
        Nothing       -> FromFREDKeyText Key.fromText
      where
        oldGHC = id

instance FromFRED1 KM.KeyMap where
    liftParseFRED _ p _ = withObject "KeyMap" $ \obj ->
        traverse p obj

instance FromFRED v => FromFRED (KM.KeyMap v) where
    parseFRED = parseFRED1

instance FromFRED Value where
    parseFRED = pure

-- | Read from bytes only. A string is an error, since it does not say how the
-- bytes are encoded.
instance FromFRED BS.ByteString where
    parseFRED = withBytes "ByteString" pure

instance FromFRED L.ByteString where
    parseFRED = withBytes "Lazy ByteString" $ pure . L.fromStrict

instance FromFRED ShortByteString where
    parseFRED = withBytes "ShortByteString" $ pure . toShort

-- | Only from @inf@, @-inf@ and @nan@.
instance FromFRED NonFinite where
    parseFRED value = case untag value of
        NonFinite x -> pure x
        v           -> typeMismatch "non-finite Number" v

-- | Only from a literal, not from a string.
instance FromFRED Temporal where
    parseFRED value = case untag value of
        Temporal t -> pure t
        v          -> typeMismatch "Date or Time" v

instance FromFRED DotNetTime where
    parseFRED = withText "DotNetTime" $ \t ->
        let (s,m) = T.splitAt (T.length t - 5) t
            t'    = T.concat [s,".",m]
        in case parseTimeM True defaultTimeLocale "/Date(%s%Q)/" (unpack t') of
             Just d -> pure (DotNetTime d)
             _      -> fail "could not parse .NET time"

-------------------------------------------------------------------------------
-- primitive
-------------------------------------------------------------------------------

instance FromFRED a => FromFRED (PM.Array a) where
  -- note: we could do better than this if vector exposed the data
  -- constructor in Data.Vector.
  parseFRED = fmap Exts.fromList . parseFRED

instance FromFRED a => FromFRED (PM.SmallArray a) where
  parseFRED = fmap Exts.fromList . parseFRED

instance (PM.Prim a,FromFRED a) => FromFRED (PM.PrimArray a) where
  parseFRED = fmap Exts.fromList . parseFRED

-------------------------------------------------------------------------------
-- time
-------------------------------------------------------------------------------

-- | Parse a value that FRED has a literal for, also from the string that JSON
-- has instead.
parseTemporal :: String -> (Temporal -> Maybe a) -> (Text -> Parser a) -> Value -> Parser a
parseTemporal name fromLiteral fromText value = case untag value of
    Temporal t | Just x <- fromLiteral t -> pure x
    String t                             -> fromText t
    v                                    -> prependContext name (typeMismatch name v)

instance FromFRED Day where
    parseFRED = parseTemporal "Day" (\t -> case t of Date d -> Just d; _ -> Nothing) (Time.run Time.parseDay)

instance FromFREDKey Day where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseDay)


instance FromFRED TimeOfDay where
    parseFRED = parseTemporal "TimeOfDay" (\t -> case t of Time x -> Just x; _ -> Nothing) (Time.run Time.parseTimeOfDay)

instance FromFREDKey TimeOfDay where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseTimeOfDay)


instance FromFRED LocalTime where
    parseFRED = parseTemporal "LocalTime" (\t -> case t of LocalDateTime x -> Just x; _ -> Nothing) (Time.run Time.parseLocalTime)

instance FromFREDKey LocalTime where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseLocalTime)


-- | A date-time with an offset. The string formats of @aeson@ are read too:
--
-- @YYYY-MM-DD HH:MMZ@
-- @YYYY-MM-DD HH:MM:SSZ@
-- @YYYY-MM-DD HH:MM:SS.SSSZ@
--
-- The first space may instead be a @T@, and the second space is
-- optional.  The @Z@ represents UTC.  The @Z@ may be replaced with a
-- time zone offset of the form @+0000@ or @-08:00@, where the first
-- two digits are hours, the @:@ is optional and the second two digits
-- (also optional) are minutes.
instance FromFRED ZonedTime where
    parseFRED = parseTemporal "ZonedTime" (\t -> case t of OffsetDateTime x -> Just x; _ -> Nothing) (Time.run Time.parseZonedTime)

instance FromFREDKey ZonedTime where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseZonedTime)


-- | A date-time with any offset. The second 60 is an error unless the time is
-- 23:59:60 in UTC, since the type would change it to the next minute.
instance FromFRED UTCTime where
    parseFRED value = case untag value of
        Temporal (OffsetDateTime t)
            | todSec (localTimeOfDay (zonedTimeToLocalTime t)) >= 60, utctDayTime utcTime < 86400 ->
                prependContext "UTCTime" $ fail "a second 60 that is not 23:59:60 in UTC"
            | otherwise -> pure utcTime
          where utcTime = zonedTimeToUTC t
        v -> parseTemporal "UTCTime" (const Nothing) (Time.run Time.parseUTCTime) v

instance FromFREDKey UTCTime where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseUTCTime)


-- | This instance includes a bounds check to prevent maliciously
-- large inputs to fill up the memory of the target system. You can
-- newtype 'Scientific' and provide your own instance using
-- 'withScientific' if you want to allow larger inputs.
instance FromFRED NominalDiffTime where
    parseFRED = withBoundedScientific "NominalDiffTime" $ pure . realToFrac


-- | This instance includes a bounds check to prevent maliciously
-- large inputs to fill up the memory of the target system. You can
-- newtype 'Scientific' and provide your own instance using
-- 'withScientific' if you want to allow larger inputs.
instance FromFRED DiffTime where
    parseFRED = withBoundedScientific "DiffTime" $ pure . realToFrac

instance FromFRED SystemTime where
    parseFRED v = prependContext "SystemTime" $ do
        n <- parseFRED v
        let n' = floor (n * fromInteger (resolution n) :: Nano)
        let (secs, nano) = n' `divMod` resolution n
        return (MkSystemTime (fromInteger secs) (fromInteger nano))

instance FromFRED CalendarDiffTime where
    parseFRED = withObject "CalendarDiffTime" $ \obj -> CalendarDiffTime
        <$> obj .: "months"
        <*> obj .: "time"

instance FromFRED CalendarDiffDays where
    parseFRED = withObject "CalendarDiffDays" $ \obj -> CalendarDiffDays
        <$> obj .: "months"
        <*> obj .: "days"

instance FromFRED DayOfWeek where
    parseFRED = withText "DaysOfWeek" parseDayOfWeek

parseDayOfWeek :: T.Text -> Parser DayOfWeek
parseDayOfWeek t = case T.toLower t of
    "monday"    -> return Monday
    "tuesday"   -> return Tuesday
    "wednesday" -> return Wednesday
    "thursday"  -> return Thursday
    "friday"    -> return Friday
    "saturday"  -> return Saturday
    "sunday"    -> return Sunday
    _           -> fail "Invalid week day"

instance FromFREDKey DayOfWeek where
    fromFREDKey = FromFREDKeyTextParser parseDayOfWeek

instance FromFRED QuarterOfYear where
    parseFRED = withText "QuarterOfYear" (Time.run Time.parseQuarterOfYear)

instance FromFREDKey QuarterOfYear where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseQuarterOfYear)

instance FromFRED Quarter where
    parseFRED = withText "Quarter" (Time.run Time.parseQuarter)

instance FromFREDKey Quarter where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseQuarter)

instance FromFRED Month where
    parseFRED = withText "Month" (Time.run Time.parseMonth)

instance FromFREDKey Month where
    fromFREDKey = FromFREDKeyTextParser (Time.run Time.parseMonth)

-------------------------------------------------------------------------------
-- base Down
-------------------------------------------------------------------------------

deriving via Identity instance FromFRED1 Down

deriving via (a :: Type) instance FromFRED a => FromFRED (Down a)

-------------------------------------------------------------------------------
-- base Monoid/Semigroup
-------------------------------------------------------------------------------

deriving via Identity instance FromFRED1 Monoid.Dual
deriving via (a :: Type) instance FromFRED a => FromFRED (Monoid.Dual a)

deriving via Maybe instance FromFRED1 Monoid.First
deriving via Maybe a instance FromFRED a => FromFRED (Monoid.First a)

deriving via Maybe instance FromFRED1 Monoid.Last
deriving via Maybe a instance FromFRED a => FromFRED (Monoid.Last a)

deriving via Identity instance FromFRED1 Semigroup.Min
deriving via (a :: Type) instance FromFRED a => FromFRED (Semigroup.Min a)

deriving via Identity instance FromFRED1 Semigroup.Max
deriving via (a :: Type) instance FromFRED a => FromFRED (Semigroup.Max a)

deriving via Identity instance FromFRED1 Semigroup.First
deriving via (a :: Type) instance FromFRED a => FromFRED (Semigroup.First a)

deriving via Identity instance FromFRED1 Semigroup.Last
deriving via (a :: Type) instance FromFRED a => FromFRED (Semigroup.Last a)

deriving via Identity instance FromFRED1 Semigroup.WrappedMonoid
deriving via (a :: Type) instance FromFRED a => FromFRED (Semigroup.WrappedMonoid a)

deriving via Identity instance FromFRED1 Semigroup.Sum
deriving via (a :: Type) instance FromFRED a => FromFRED (Semigroup.Sum a)

deriving via Identity instance FromFRED1 Semigroup.Product
deriving via (a :: Type) instance FromFRED a => FromFRED (Semigroup.Product a)

deriving via Bool instance FromFRED Semigroup.All

deriving via Bool instance FromFRED Semigroup.Any


-------------------------------------------------------------------------------
-- data-fix
-------------------------------------------------------------------------------

instance FromFRED1 f => FromFRED (F.Fix f) where
    parseFRED = go where go = coerce (liftParseFRED @f Nothing go parseFREDList)

instance (FromFRED1 f, Functor f) => FromFRED (F.Mu f) where
    parseFRED = fmap (F.unfoldMu F.unFix) . parseFRED

instance (FromFRED1 f, Functor f) => FromFRED (F.Nu f) where
    parseFRED = fmap (F.unfoldNu F.unFix) . parseFRED

-------------------------------------------------------------------------------
-- network-uri
-------------------------------------------------------------------------------

instance FromFRED URI.URI where
    parseFRED = withText "URI" parseURI

instance FromFREDKey URI.URI where
    fromFREDKey = FromFREDKeyTextParser parseURI

parseURI :: Text -> Parser URI.URI
parseURI t = case URI.parseURI (T.unpack t) of
    Nothing -> fail "Invalid URI"
    Just x  -> return x

-------------------------------------------------------------------------------
-- strict
-------------------------------------------------------------------------------

instance (FromFRED a, FromFRED b) => FromFRED (S.These a b) where
    parseFRED = fmap S.toStrict . parseFRED

instance FromFRED2 S.These where
    liftParseFRED2 oa pa pas ob pb pbs = fmap S.toStrict . liftParseFRED2 oa pa pas ob pb pbs

instance FromFRED a => FromFRED1 (S.These a) where
    liftParseFRED oa pa pas = fmap S.toStrict . liftParseFRED oa pa pas

instance (FromFRED a, FromFRED b) => FromFRED (S.Pair a b) where
    parseFRED = fmap S.toStrict . parseFRED

instance FromFRED2 S.Pair where
    liftParseFRED2 oa pa pas ob pb pbs = fmap S.toStrict . liftParseFRED2 oa pa pas ob pb pbs

instance FromFRED a => FromFRED1 (S.Pair a) where
    liftParseFRED oa pa pas = fmap S.toStrict . liftParseFRED oa pa pas

instance (FromFRED a, FromFRED b) => FromFRED (S.Either a b) where
    parseFRED = fmap S.toStrict . parseFRED

instance FromFRED2 S.Either where
    liftParseFRED2 oa pa pas ob pb pbs = fmap S.toStrict . liftParseFRED2 oa pa pas ob pb pbs

instance FromFRED a => FromFRED1 (S.Either a) where
    liftParseFRED oa pa pas = fmap S.toStrict . liftParseFRED oa pa pas

instance FromFRED a => FromFRED (S.Maybe a) where
    parseFRED = fmap S.toStrict . parseFRED
    omittedField = fmap S.toStrict omittedField

instance FromFRED1 S.Maybe where
    liftParseFRED oa pa pas = fmap S.toStrict . liftParseFRED oa pa pas
    liftOmittedField = fmap S.toStrict . liftOmittedField

-------------------------------------------------------------------------------
-- tagged
-------------------------------------------------------------------------------

instance FromFRED1 Proxy where
    liftParseFRED _ _ _ _ = pure Proxy
    liftOmittedField _ = Just Proxy

instance FromFRED (Proxy a) where
    parseFRED _ = pure Proxy
    omittedField = Just Proxy

instance FromFRED2 Tagged where
    liftParseFRED2 _ _ _ _ p _ = coerce p
    liftOmittedField2 _ = coerce

instance FromFRED1 (Tagged a) where
    liftParseFRED _ p _ = coerce p
    liftOmittedField = coerce

instance FromFRED b => FromFRED (Tagged a b) where
    parseFRED = parseFRED1
    omittedField = coerce (omittedField @b)

instance FromFREDKey b => FromFREDKey (Tagged a b) where
    fromFREDKey = coerceFromFREDKeyFunction (fromFREDKey :: FromFREDKeyFunction b)
    fromFREDKeyList = coerce (fromFREDKeyList @b)

-------------------------------------------------------------------------------
-- these
-------------------------------------------------------------------------------

instance (FromFRED a, FromFRED b) => FromFRED (These a b) where
    parseFRED = withObject "These a b" (p . KM.toList)
      where
        p [("This", a), ("That", b)] = These <$> parseFRED a <*> parseFRED b
        p [("That", b), ("This", a)] = These <$> parseFRED a <*> parseFRED b
        p [("This", a)] = This <$> parseFRED a
        p [("That", b)] = That <$> parseFRED b
        p _  = fail "Expected object with 'This' and 'That' keys only"

instance FromFRED a => FromFRED1 (These a) where
    liftParseFRED _ pb _ = withObject "These a b" (p . KM.toList)
      where
        p [("This", a), ("That", b)] = These <$> parseFRED a <*> pb b
        p [("That", b), ("This", a)] = These <$> parseFRED a <*> pb b
        p [("This", a)] = This <$> parseFRED a
        p [("That", b)] = That <$> pb b
        p _  = fail "Expected object with 'This' and 'That' keys only"

instance FromFRED2 These where
    liftParseFRED2 _ pa _ _ pb _ = withObject "These a b" (p . KM.toList)
      where
        p [("This", a), ("That", b)] = These <$> pa a <*> pb b
        p [("That", b), ("This", a)] = These <$> pa a <*> pb b
        p [("This", a)] = This <$> pa a
        p [("That", b)] = That <$> pb b
        p _  = fail "Expected object with 'This' and 'That' keys only"

instance (FromFRED1 f, FromFRED1 g) => FromFRED1 (These1 f g) where
    liftParseFRED o px pl = withObject "These1" (p . KM.toList)
      where
        p [("This", a), ("That", b)] = These1 <$> liftParseFRED o px pl a <*> liftParseFRED o px pl b
        p [("That", b), ("This", a)] = These1 <$> liftParseFRED o px pl a <*> liftParseFRED o px pl b
        p [("This", a)] = This1 <$> liftParseFRED o px pl a
        p [("That", b)] = That1 <$> liftParseFRED o px pl b
        p _  = fail "Expected object with 'This' and 'That' keys only"

instance (FromFRED1 f, FromFRED1 g, FromFRED a) => FromFRED (These1 f g a) where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- Instances for converting from map keys
-------------------------------------------------------------------------------

instance (FromFRED a, FromFRED b) => FromFREDKey (a,b)
instance (FromFRED a, FromFRED b, FromFRED c) => FromFREDKey (a,b,c)
instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d) => FromFREDKey (a,b,c,d)

instance FromFREDKey Char where
    fromFREDKey = FromFREDKeyTextParser parseChar
    fromFREDKeyList = FromFREDKeyText T.unpack

instance (FromFREDKey a, FromFRED a) => FromFREDKey [a] where
    fromFREDKey = fromFREDKeyList

-------------------------------------------------------------------------------
-- Tuple instances, see tuple-instances-from.hs
-------------------------------------------------------------------------------

instance FromFRED2 (,) where
    liftParseFRED2 _ pA _ _ pB _ = withArray "(a, b)" $ \t ->
        let n = V.length t
        in if n == 2
            then (,)
                <$> parseFREDElemAtIndex pA 0 t
                <*> parseFREDElemAtIndex pB 1 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 2"

instance (FromFRED a) => FromFRED1 ((,) a) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b) => FromFRED (a, b) where
    parseFRED = parseFRED2


instance (FromFRED a) => FromFRED2 ((,,) a) where
    liftParseFRED2 _ pB _ _ pC _ = withArray "(a, b, c)" $ \t ->
        let n = V.length t
        in if n == 3
            then (,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex pB 1 t
                <*> parseFREDElemAtIndex pC 2 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 3"

instance (FromFRED a, FromFRED b) => FromFRED1 ((,,) a b) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c) => FromFRED (a, b, c) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b) => FromFRED2 ((,,,) a b) where
    liftParseFRED2 _ pC _ _ pD _ = withArray "(a, b, c, d)" $ \t ->
        let n = V.length t
        in if n == 4
            then (,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex pC 2 t
                <*> parseFREDElemAtIndex pD 3 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 4"

instance (FromFRED a, FromFRED b, FromFRED c) => FromFRED1 ((,,,) a b c) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d) => FromFRED (a, b, c, d) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c) => FromFRED2 ((,,,,) a b c) where
    liftParseFRED2 _ pD _ _ pE _ = withArray "(a, b, c, d, e)" $ \t ->
        let n = V.length t
        in if n == 5
            then (,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex pD 3 t
                <*> parseFREDElemAtIndex pE 4 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 5"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d) => FromFRED1 ((,,,,) a b c d) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e) => FromFRED (a, b, c, d, e) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d) => FromFRED2 ((,,,,,) a b c d) where
    liftParseFRED2 _ pE _ _ pF _ = withArray "(a, b, c, d, e, f)" $ \t ->
        let n = V.length t
        in if n == 6
            then (,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex pE 4 t
                <*> parseFREDElemAtIndex pF 5 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 6"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e) => FromFRED1 ((,,,,,) a b c d e) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f) => FromFRED (a, b, c, d, e, f) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e) => FromFRED2 ((,,,,,,) a b c d e) where
    liftParseFRED2 _ pF _ _ pG _ = withArray "(a, b, c, d, e, f, g)" $ \t ->
        let n = V.length t
        in if n == 7
            then (,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex pF 5 t
                <*> parseFREDElemAtIndex pG 6 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 7"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f) => FromFRED1 ((,,,,,,) a b c d e f) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g) => FromFRED (a, b, c, d, e, f, g) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f) => FromFRED2 ((,,,,,,,) a b c d e f) where
    liftParseFRED2 _ pG _ _ pH _ = withArray "(a, b, c, d, e, f, g, h)" $ \t ->
        let n = V.length t
        in if n == 8
            then (,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex pG 6 t
                <*> parseFREDElemAtIndex pH 7 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 8"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g) => FromFRED1 ((,,,,,,,) a b c d e f g) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h) => FromFRED (a, b, c, d, e, f, g, h) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g) => FromFRED2 ((,,,,,,,,) a b c d e f g) where
    liftParseFRED2 _ pH _ _ pI _ = withArray "(a, b, c, d, e, f, g, h, i)" $ \t ->
        let n = V.length t
        in if n == 9
            then (,,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex parseFRED 6 t
                <*> parseFREDElemAtIndex pH 7 t
                <*> parseFREDElemAtIndex pI 8 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 9"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h) => FromFRED1 ((,,,,,,,,) a b c d e f g h) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i) => FromFRED (a, b, c, d, e, f, g, h, i) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h) => FromFRED2 ((,,,,,,,,,) a b c d e f g h) where
    liftParseFRED2 _ pI _ _ pJ _ = withArray "(a, b, c, d, e, f, g, h, i, j)" $ \t ->
        let n = V.length t
        in if n == 10
            then (,,,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex parseFRED 6 t
                <*> parseFREDElemAtIndex parseFRED 7 t
                <*> parseFREDElemAtIndex pI 8 t
                <*> parseFREDElemAtIndex pJ 9 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 10"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i) => FromFRED1 ((,,,,,,,,,) a b c d e f g h i) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j) => FromFRED (a, b, c, d, e, f, g, h, i, j) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i) => FromFRED2 ((,,,,,,,,,,) a b c d e f g h i) where
    liftParseFRED2 _ pJ _ _ pK _ = withArray "(a, b, c, d, e, f, g, h, i, j, k)" $ \t ->
        let n = V.length t
        in if n == 11
            then (,,,,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex parseFRED 6 t
                <*> parseFREDElemAtIndex parseFRED 7 t
                <*> parseFREDElemAtIndex parseFRED 8 t
                <*> parseFREDElemAtIndex pJ 9 t
                <*> parseFREDElemAtIndex pK 10 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 11"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j) => FromFRED1 ((,,,,,,,,,,) a b c d e f g h i j) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k) => FromFRED (a, b, c, d, e, f, g, h, i, j, k) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j) => FromFRED2 ((,,,,,,,,,,,) a b c d e f g h i j) where
    liftParseFRED2 _ pK _ _ pL _ = withArray "(a, b, c, d, e, f, g, h, i, j, k, l)" $ \t ->
        let n = V.length t
        in if n == 12
            then (,,,,,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex parseFRED 6 t
                <*> parseFREDElemAtIndex parseFRED 7 t
                <*> parseFREDElemAtIndex parseFRED 8 t
                <*> parseFREDElemAtIndex parseFRED 9 t
                <*> parseFREDElemAtIndex pK 10 t
                <*> parseFREDElemAtIndex pL 11 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 12"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k) => FromFRED1 ((,,,,,,,,,,,) a b c d e f g h i j k) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l) => FromFRED (a, b, c, d, e, f, g, h, i, j, k, l) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k) => FromFRED2 ((,,,,,,,,,,,,) a b c d e f g h i j k) where
    liftParseFRED2 _ pL _ _ pM _ = withArray "(a, b, c, d, e, f, g, h, i, j, k, l, m)" $ \t ->
        let n = V.length t
        in if n == 13
            then (,,,,,,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex parseFRED 6 t
                <*> parseFREDElemAtIndex parseFRED 7 t
                <*> parseFREDElemAtIndex parseFRED 8 t
                <*> parseFREDElemAtIndex parseFRED 9 t
                <*> parseFREDElemAtIndex parseFRED 10 t
                <*> parseFREDElemAtIndex pL 11 t
                <*> parseFREDElemAtIndex pM 12 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 13"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l) => FromFRED1 ((,,,,,,,,,,,,) a b c d e f g h i j k l) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l, FromFRED m) => FromFRED (a, b, c, d, e, f, g, h, i, j, k, l, m) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l) => FromFRED2 ((,,,,,,,,,,,,,) a b c d e f g h i j k l) where
    liftParseFRED2 _ pM _ _ pN _ = withArray "(a, b, c, d, e, f, g, h, i, j, k, l, m, n)" $ \t ->
        let n = V.length t
        in if n == 14
            then (,,,,,,,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex parseFRED 6 t
                <*> parseFREDElemAtIndex parseFRED 7 t
                <*> parseFREDElemAtIndex parseFRED 8 t
                <*> parseFREDElemAtIndex parseFRED 9 t
                <*> parseFREDElemAtIndex parseFRED 10 t
                <*> parseFREDElemAtIndex parseFRED 11 t
                <*> parseFREDElemAtIndex pM 12 t
                <*> parseFREDElemAtIndex pN 13 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 14"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l, FromFRED m) => FromFRED1 ((,,,,,,,,,,,,,) a b c d e f g h i j k l m) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l, FromFRED m, FromFRED n) => FromFRED (a, b, c, d, e, f, g, h, i, j, k, l, m, n) where
    parseFRED = parseFRED2


instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l, FromFRED m) => FromFRED2 ((,,,,,,,,,,,,,,) a b c d e f g h i j k l m) where
    liftParseFRED2 _ pN _ _ pO _ = withArray "(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o)" $ \t ->
        let n = V.length t
        in if n == 15
            then (,,,,,,,,,,,,,,)
                <$> parseFREDElemAtIndex parseFRED 0 t
                <*> parseFREDElemAtIndex parseFRED 1 t
                <*> parseFREDElemAtIndex parseFRED 2 t
                <*> parseFREDElemAtIndex parseFRED 3 t
                <*> parseFREDElemAtIndex parseFRED 4 t
                <*> parseFREDElemAtIndex parseFRED 5 t
                <*> parseFREDElemAtIndex parseFRED 6 t
                <*> parseFREDElemAtIndex parseFRED 7 t
                <*> parseFREDElemAtIndex parseFRED 8 t
                <*> parseFREDElemAtIndex parseFRED 9 t
                <*> parseFREDElemAtIndex parseFRED 10 t
                <*> parseFREDElemAtIndex parseFRED 11 t
                <*> parseFREDElemAtIndex parseFRED 12 t
                <*> parseFREDElemAtIndex pN 13 t
                <*> parseFREDElemAtIndex pO 14 t
            else fail $ "cannot unpack array of length " ++ show n ++ " into a tuple of length 15"

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l, FromFRED m, FromFRED n) => FromFRED1 ((,,,,,,,,,,,,,,) a b c d e f g h i j k l m n) where
    liftParseFRED = liftParseFRED2 omittedField parseFRED parseFREDList

instance (FromFRED a, FromFRED b, FromFRED c, FromFRED d, FromFRED e, FromFRED f, FromFRED g, FromFRED h, FromFRED i, FromFRED j, FromFRED k, FromFRED l, FromFRED m, FromFRED n, FromFRED o) => FromFRED (a, b, c, d, e, f, g, h, i, j, k, l, m, n, o) where
    parseFRED = parseFRED2
