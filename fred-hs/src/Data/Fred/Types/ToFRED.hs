{-# LANGUAGE DefaultSignatures #-}
{-# LANGUAGE DerivingVia #-}
{-# LANGUAGE EmptyCase #-}
{-# LANGUAGE EmptyDataDecls #-}
{-# LANGUAGE FlexibleContexts #-}
{-# LANGUAGE FlexibleInstances #-}
{-# LANGUAGE FunctionalDependencies #-}
{-# LANGUAGE GADTs #-}
{-# LANGUAGE InstanceSigs #-}
{-# LANGUAGE OverloadedStrings #-}
{-# LANGUAGE PolyKinds #-}
{-# LANGUAGE RecordWildCards #-}
{-# LANGUAGE ScopedTypeVariables #-}
{-# LANGUAGE StandaloneDeriving #-}
{-# LANGUAGE TypeApplications #-}
{-# LANGUAGE TypeOperators #-}
{-# LANGUAGE UndecidableInstances #-}

module Data.Fred.Types.ToFRED
    (
    -- * Core FRED classes
      ToFRED(..)
    -- * Liftings to unary and binary type constructors
    , ToFRED1(..)
    , toFRED1
    , toEncoding1
    , omitField1
    , ToFRED2(..)
    , toFRED2
    , toEncoding2
    , omitField2
    -- * Generic FRED classes
    , GToFRED'(..)
    , ToArgs(..)
    , genericToFRED
    , genericToEncoding
    , genericLiftToFRED
    , genericLiftToEncoding
    -- * Classes and types for map keys
    , ToFREDKey(..)
    , ToFREDKeyFunction(..)
    , toFREDKeyText
    , toFREDKeyKey
    , contramapToFREDKeyFunction

    , GToFREDKey()
    , genericToFREDKey

    -- * Object key-value pairs
    , KeyValue(..)
    , KeyValueOmit(..)
    , KeyValuePair(..)
    , FromPairs(..)
    -- * Functions needed for documentation
    -- * Encoding functions
    , listEncoding
    , listValue
    ) where

import Data.Fred.Internal.Prelude

import Control.Monad.ST (ST)
import Data.Fred.Encoding (Encoding, Encoding', Series, dict, emptyArray_)
import Data.Fred.Encoding.Internal ((>*<))
import Data.Fred.Internal.Functions (mapKeyVal, mapKeyValO)
import Data.Fred.Types.Generic (AllNullary, False, IsRecord, One, ProductSize, Tagged2(..), True, Zero, productSize)
import Data.Fred.Types.Internal
import qualified Data.Fred.Key as Key
import qualified Data.Fred.KeyMap as KM
import Data.Bits (unsafeShiftR)
import Data.ByteString.Short (ShortByteString, fromShort)
import Data.Fred.Types.Scalar (toNonFinite)
import Data.Complex (Complex(..))
import Data.DList (DList)
import Data.Fixed (Fixed, HasResolution, Nano)
import Data.Foldable (toList)
import Data.Functor.Compose (Compose(..))
import Data.Functor.Contravariant (Contravariant (..))
import Data.Functor.Identity (Identity(..))
import Data.Functor.Product (Product(..))
import Data.Functor.Sum (Sum(..))
import Data.Functor.These (These1 (..))
import Data.Kind (Type)
import Data.List (intersperse)
import Data.List.NonEmpty (NonEmpty(..))
import Data.Maybe (isNothing)
import Data.Ord (Down (..))
import Data.Ratio (Ratio, denominator, numerator)
import Data.Tagged (Tagged(..))
import Data.These (These (..))
import Data.Time (Day, DiffTime, LocalTime, NominalDiffTime, TimeOfDay, ZonedTime, utc, utcToZonedTime)
import Data.Time.Calendar.Month (Month)
import Data.Time.Calendar.Quarter (Quarter, QuarterOfYear (..))
import Data.Time.Calendar (CalendarDiffDays (..), DayOfWeek (..))
import Data.Time.LocalTime (CalendarDiffTime (..))
import Data.Time.Clock.System (SystemTime (..))
import Data.Time.Format (FormatTime, formatTime, defaultTimeLocale)
import Data.Tuple (Solo (..))
import Data.Version (Version, showVersion)
import Foreign.Storable (Storable)
import Foreign.C.Types (CTime (..))
import GHC.Generics
import qualified Data.Fred.Encoding as E
import qualified Data.Fred.Encoding.Internal as E (InArray, comma, econcat, retagEncoding, key)
import qualified Data.ByteString as BS
import qualified Data.ByteString.Lazy as L
import qualified Data.DList as DList
import qualified Data.DList.DNonEmpty as DNE
import qualified Data.Fix as F
import qualified Data.HashMap.Strict as H
import qualified Data.HashSet as HashSet
import qualified Data.IntMap as IntMap
import qualified Data.IntSet as IntSet
import qualified Data.List.NonEmpty as NE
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
import qualified Data.Vector.Mutable as VM
import qualified Data.Vector.Primitive as VP
import qualified Data.Vector.Storable as VS
import qualified Data.Vector.Unboxed as VU
import qualified Network.URI as URI

import qualified Data.Fred.Encoding.Builder as EB
import qualified Data.ByteString.Builder as B

import qualified GHC.Exts as Exts
import qualified Data.Primitive.Array as PM
import qualified Data.Primitive.SmallArray as PM
import qualified Data.Primitive.Types as PM
import qualified Data.Primitive.PrimArray as PM

toFREDPair :: (a -> Value) -> (b -> Value) -> (a, b) -> Value
toFREDPair a b = liftToFRED2 (const False) a (listValue a) (const False) b (listValue b)

realFloatToFRED :: RealFloat a => a -> Value
realFloatToFRED d = maybe (Number $ Scientific.fromFloatDigits d) NonFinite (toNonFinite d)

-------------------------------------------------------------------------------
-- Generics
-------------------------------------------------------------------------------

-- | Class of generic representation types that can be converted to
-- FRED.
class GToFRED' enc arity f where
    -- | This method (applied to 'defaultOptions') is used as the
    -- default generic implementation of 'toFRED'
    -- (with @enc ~ 'Value'@ and @arity ~ 'Zero'@)
    -- and 'liftToFRED' (if the @arity@ is 'One').
    --
    -- It also provides a generic implementation of 'toEncoding'
    -- (with @enc ~ 'Encoding'@ and @arity ~ 'Zero'@)
    -- and 'liftToEncoding' (if the @arity@ is 'One').
    gToFRED :: Options -> ToArgs enc arity a -> f a -> enc

-- | A 'ToArgs' value either stores nothing (for 'ToFRED') or it stores the three
-- function arguments that encode occurrences of the type parameter (for
-- 'ToFRED1').
data ToArgs res arity a where
    NoToArgs :: ToArgs res Zero a
    To1Args  :: (a -> Bool) -> (a -> res) -> ([a] -> res) -> ToArgs res One a

-- | A configurable generic FRED creator. This function applied to
-- 'defaultOptions' is used as the default for 'toFRED' when the type
-- is an instance of 'Generic'.
genericToFRED :: (Generic a, GToFRED' Value Zero (Rep a))
              => Options -> a -> Value
genericToFRED opts = gToFRED opts NoToArgs . from

-- | A configurable generic FRED creator. This function applied to
-- 'defaultOptions' is used as the default for 'liftToFRED' when the type
-- is an instance of 'Generic1'.
genericLiftToFRED :: (Generic1 f, GToFRED' Value One (Rep1 f))
                  => Options -> (a -> Bool) -> (a -> Value) -> ([a] -> Value)
                  -> f a -> Value
genericLiftToFRED opts o tj tjl = gToFRED opts (To1Args o tj tjl) . from1

-- | A configurable generic FRED encoder. This function applied to
-- 'defaultOptions' is used as the default for 'toEncoding' when the type
-- is an instance of 'Generic'.
genericToEncoding :: (Generic a, GToFRED' Encoding Zero (Rep a))
                  => Options -> a -> Encoding
genericToEncoding opts = gToFRED opts NoToArgs . from

-- | A configurable generic FRED encoder. This function applied to
-- 'defaultOptions' is used as the default for 'liftToEncoding' when the type
-- is an instance of 'Generic1'.
genericLiftToEncoding :: (Generic1 f, GToFRED' Encoding One (Rep1 f))
                      => Options -> (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding)
                      -> f a -> Encoding
genericLiftToEncoding opts o te tel = gToFRED opts (To1Args o te tel) . from1

-------------------------------------------------------------------------------
-- Class
-------------------------------------------------------------------------------

-- | A type that can be converted to FRED.
--
-- Instances in general /must/ specify 'toFRED' and /should/ (but don't need
-- to) specify 'toEncoding'.
--
-- An example type and instance:
--
-- @
-- \-- Allow ourselves to write 'Text' literals.
-- {-\# LANGUAGE OverloadedStrings #-}
--
-- data Coord = Coord { x :: Double, y :: Double }
--
-- instance 'ToFRED' Coord where
--   'toFRED' (Coord x y) = 'object' [\"x\" '.=' x, \"y\" '.=' y]
--
--   'toEncoding' (Coord x y) = 'pairs' (\"x\" '.=' x '<>' \"y\" '.=' y)
-- @
--
-- Instead of manually writing your 'ToFRED' instance, there are two options
-- to do it automatically:
--
-- * "Data.Fred.TH" provides Template Haskell functions which will derive an
-- instance at compile time. The generated instance is optimized for your type
-- so it will probably be more efficient than the following option.
--
-- * The compiler can provide a default generic implementation for
-- 'toFRED'.
--
-- To use the second, simply add a @deriving 'Generic'@ clause to your
-- datatype and declare a 'ToFRED' instance. If you require nothing other than
-- 'defaultOptions', it is sufficient to write (and this is the only
-- alternative where the default 'toFRED' implementation is sufficient):
--
-- @
-- {-\# LANGUAGE DeriveGeneric \#-}
--
-- import "GHC.Generics"
--
-- data Coord = Coord { x :: Double, y :: Double } deriving 'Generic'
--
-- instance 'ToFRED' Coord where
--     'toEncoding' = 'genericToEncoding' 'defaultOptions'
-- @
--
-- or more conveniently using the [DerivingVia extension](https://downloads.haskell.org/ghc/9.2.3/docs/html/users_guide/exts/deriving_via.html)
--
-- @
-- deriving via 'Generically' Coord instance 'ToFRED' Coord
-- @
--
-- If on the other hand you wish to customize the generic decoding, you have
-- to implement both methods:
--
-- @
-- customOptions = 'defaultOptions'
--                 { 'fieldLabelModifier' = 'map' 'Data.Char.toUpper'
--                 }
--
-- instance 'ToFRED' Coord where
--     'toFRED'     = 'genericToFRED' customOptions
--     'toEncoding' = 'genericToEncoding' customOptions
-- @
--
-- Previous versions of this library only had the 'toFRED' method. Adding
-- 'toEncoding' had two reasons:
--
-- 1. 'toEncoding' is more efficient for the common case that the output of
-- 'toFRED' is directly serialized to a @ByteString@.
-- Further, expressing either method in terms of the other would be
-- non-optimal.
--
-- 2. The choice of defaults allows a smooth transition for existing users:
-- Existing instances that do not define 'toEncoding' still
-- compile and have the correct semantics. This is ensured by making
-- the default implementation of 'toEncoding' use 'toFRED'. This produces
-- correct results, but since it performs an intermediate conversion to a
-- 'Value', it will be less efficient than directly emitting an 'Encoding'.
-- (this also means that specifying nothing more than
-- @instance ToFRED Coord@ would be sufficient as a generically decoding
-- instance, but there probably exists no good reason to not specify
-- 'toEncoding' in new instances.)
class ToFRED a where
    -- | Convert a Haskell value to a FRED-friendly intermediate type.
    toFRED     :: a -> Value

    default toFRED :: (Generic a, GToFRED' Value Zero (Rep a)) => a -> Value
    toFRED = genericToFRED defaultOptions

    -- | Encode a Haskell value as FRED.
    --
    -- The default implementation of this method creates an
    -- intermediate 'Value' using 'toFRED'.  This provides
    -- source-level compatibility for people upgrading from older
    -- versions of this library, but obviously offers no performance
    -- advantage.
    --
    -- To benefit from direct encoding, you /must/ provide an
    -- implementation for this method.  The easiest way to do so is by
    -- having your types implement 'Generic' using the @DeriveGeneric@
    -- extension, and then have GHC generate a method body as follows.
    --
    -- @
    -- instance 'ToFRED' Coord where
    --     'toEncoding' = 'genericToEncoding' 'defaultOptions'
    -- @
    toEncoding :: a -> Encoding
    toEncoding = E.value . toFRED

    toFREDList :: [a] -> Value
    toFREDList = listValue toFRED

    toEncodingList :: [a] -> Encoding
    toEncodingList = listEncoding toEncoding

    -- | Defines when it is acceptable to omit a field of this type from a record.
    -- Used by @('.?=')@ operator, and Generics and TH deriving
    -- with @'omitNothingFields' = True@.
    omitField :: a -> Bool
    omitField = const False

instance (Generic a, GToFRED' Value Zero (Rep a), GToFRED' Encoding Zero (Rep a)) => ToFRED (Generically a) where
    toFRED     = coerce (genericToFRED     defaultOptions :: a -> Value)
    toEncoding = coerce (genericToEncoding defaultOptions :: a -> Encoding)

-------------------------------------------------------------------------------
-- Object key-value pairs
-------------------------------------------------------------------------------

-- | A key-value pair for encoding a FRED object.
class KeyValue e kv | kv -> e where

    (.=) :: ToFRED v => Key -> v -> kv
    infixr 8 .=

    explicitToField :: (v -> e) -> Key -> v -> kv

instance KeyValue Encoding Series where
    (.=) = explicitToField toEncoding
    {-# INLINE (.=) #-}

    explicitToField f name value = E.pair name (f value)
    {-# INLINE explicitToField #-}

instance (key ~ Key, value ~ Value) => KeyValue Value (key, value) where
    (.=) = explicitToField toFRED
    {-# INLINE (.=) #-}

    explicitToField f name value = (name, f value)
    {-# INLINE explicitToField #-}

-- | Constructs a singleton 'KM.KeyMap'. For calling functions that
--   demand an 'Object' for constructing objects. To be used in
--   conjunction with 'mconcat'. Prefer to use 'object' where possible.
instance value ~ Value => KeyValue Value (KM.KeyMap value) where
    (.=) = explicitToField toFRED
    {-# INLINE (.=) #-}

    explicitToField f name value = KM.singleton name (f value)
    {-# INLINE explicitToField #-}

-- | An optional key-value pair for encoding to a FRED object
class KeyValue e kv => KeyValueOmit e kv | kv -> e where
    (.?=) :: ToFRED v => Key -> v -> kv
    infixr 8 .?=

    explicitToFieldOmit :: (v -> Bool) -> (v -> e) -> Key -> v -> kv

instance KeyValueOmit Encoding Series where
    name .?= value = if omitField value then mempty else name .= value
    {-# INLINE (.?=) #-}

    explicitToFieldOmit o f name value = if o value then mempty else explicitToField f name value
    {-# INLINE explicitToFieldOmit #-}

instance value ~ Value => KeyValueOmit Value (KM.KeyMap value) where
    name .?= value = if omitField value then KM.empty else name .= value
    {-# INLINE (.?=) #-}

    explicitToFieldOmit o f name value = if o value then KM.empty else explicitToField f name value
    {-# INLINE explicitToFieldOmit #-}

-------------------------------------------------------------------------------
--  Classes and types for map keys
-------------------------------------------------------------------------------

-- | Typeclass for types that can be used as the key of a map-like container
--   (like 'Map' or 'HashMap'). For example, since 'Text' has a 'ToFREDKey'
--   instance and 'Char' has a 'ToFRED' instance, we can encode a value of
--   type 'Map' 'Text' 'Char':
--
--   >>> LBC8.putStrLn $ encode $ Map.fromList [("foo" :: Text, 'a')]
--   {"foo":"a"}
--
--   Since 'Int' also has a 'ToFREDKey' instance, we can similarly write:
--
--   >>> LBC8.putStrLn $ encode $ Map.fromList [(5 :: Int, 'a')]
--   {"5":"a"}
--
--   FRED documents only accept strings as object keys. For any type
--   from @base@ that has a natural textual representation, it can be
--   expected that its 'ToFREDKey' instance will choose that representation.
--
--   For data types that lack a natural textual representation, an alternative
--   is provided. The map-like container is represented as a FRED array
--   instead of a FRED object. Each value in the array is an array with
--   exactly two values. The first is the key and the second is the value.
--
--   For example, values of type '[Text]' cannot be encoded to a
--   string, so a 'Map' with keys of type '[Text]' is encoded as follows:
--
--   >>> LBC8.putStrLn $ encode $ Map.fromList [(["foo","bar","baz" :: Text], 'a')]
--   [[["foo","bar","baz"],"a"]]
--
--   The default implementation of 'ToFREDKey' chooses this method of
--   encoding a key, using the 'ToFRED' instance of the type.
--
--   To use your own data type as the key in a map, all that is needed
--   is to write a 'ToFREDKey' (and possibly a 'FromFREDKey') instance
--   for it. If the type cannot be trivially converted to and from 'Text',
--   it is recommended that 'ToFREDKeyValue' is used. Since the default
--   implementations of the typeclass methods can build this from a
--   'ToFRED' instance, there is nothing that needs to be written:
--
--   > data Foo = Foo { fooAge :: Int, fooName :: Text }
--   >   deriving (Eq,Ord,Generic)
--   > instance ToFRED Foo
--   > instance ToFREDKey Foo
--
--   That's it. We can now write:
--
--   >>> let m = Map.fromList [(Foo 4 "bar",'a'),(Foo 6 "arg",'b')]
--   >>> LBC8.putStrLn $ encode m
--   [[{"fooName":"bar","fooAge":4},"a"],[{"fooName":"arg","fooAge":6},"b"]]
--
--   The next case to consider is if we have a type that is a
--   newtype wrapper around 'Text'. The recommended approach is to use
--   generalized newtype deriving:
--
--   > newtype RecordId = RecordId { getRecordId :: Text }
--   >   deriving (Eq,Ord,ToFREDKey)
--
--   Then we may write:
--
--   >>> LBC8.putStrLn $ encode $ Map.fromList [(RecordId "abc",'a')]
--   {"abc":"a"}
--
--   Simple sum types are a final case worth considering. Suppose we have:
--
--   > data Color = Red | Green | Blue
--   >   deriving (Show,Read,Eq,Ord)
--
--   It is possible to get the 'ToFREDKey' instance for free as we did
--   with @Foo@. However, in this case, we have a natural way to go to
--   and from 'Text' that does not require any escape sequences. So
--   'ToFREDKeyText' can be used instead of 'ToFREDKeyValue' to encode maps
--   as objects instead of arrays of pairs. This instance may be
--   implemented using generics as follows:
--
-- @
-- instance 'ToFREDKey' Color where
--   'toFREDKey' = 'genericToFREDKey' 'defaultFREDKeyOptions'
-- @
--
--   === __Low-level implementations__
--
--   The 'Show' instance can be used to help write 'ToFREDKey':
--
--   > instance ToFREDKey Color where
--   >   toFREDKey = ToFREDKeyText f g
--   >     where f = Text.pack . show
--   >           g = text . Text.pack . show
--   >           -- text function is from Data.Fred.Encoding
--
--   The situation of needing to turning function @a -> Text@ into
--   a 'ToFREDKeyFunction' is common enough that a special combinator
--   is provided for it. The above instance can be rewritten as:
--
--   > instance ToFREDKey Color where
--   >   toFREDKey = toFREDKeyText (Text.pack . show)
--
--   The performance of the above instance can be improved by
--   not using 'String' as an intermediate step when converting to
--   'Text'. One option for improving performance would be to use
--   template haskell machinery from the @text-show@ package. However,
--   even with the approach, the 'Encoding' (a wrapper around a bytestring
--   builder) is generated by encoding the 'Text' to a 'ByteString',
--   an intermediate step that could be avoided. The fastest possible
--   implementation would be:
--
--   > -- Assuming that OverloadedStrings is enabled
--   > instance ToFREDKey Color where
--   >   toFREDKey = ToFREDKeyText f g
--   >     where f x = case x of {Red -> "Red";Green ->"Green";Blue -> "Blue"}
--   >           g x = case x of {Red -> text "Red";Green -> text "Green";Blue -> text "Blue"}
--   >           -- text function is from Data.Fred.Encoding
--
--   This works because GHC can lift the encoded values out of the case
--   statements, which means that they are only evaluated once. This
--   approach should only be used when there is a serious need to
--   maximize performance.

class ToFREDKey a where
    -- | Strategy for rendering the key for a map-like container.
    toFREDKey :: ToFREDKeyFunction a
    default toFREDKey :: ToFRED a => ToFREDKeyFunction a
    toFREDKey = ToFREDKeyValue toFRED toEncoding

    -- | This is similar in spirit to the 'showsList' method of 'Show'.
    --   It makes it possible to give 'String' keys special treatment
    --   without using @OverlappingInstances@. End users should always
    --   be able to use the default implementation of this method.
    toFREDKeyList :: ToFREDKeyFunction [a]
    default toFREDKeyList :: ToFRED a => ToFREDKeyFunction [a]
    toFREDKeyList = ToFREDKeyValue toFRED toEncoding

-- | How to write a value as the key of an object.
data ToFREDKeyFunction a
    = ToFREDKeyText !(a -> Key) !(a -> Encoding' Key)
      -- ^ key is encoded to string, produces object
    | ToFREDKeyValue !(a -> Value) !(a -> Encoding)
      -- ^ key is encoded to value, produces array

-- | Helper for creating textual keys.
--
-- @
-- instance 'ToFREDKey' MyKey where
--     'toFREDKey' = 'toFREDKeyText' myKeyToText
--       where
--         myKeyToText = Text.pack . show -- or showt from text-show
-- @
toFREDKeyText :: (a -> Text) -> ToFREDKeyFunction a
toFREDKeyText f = toFREDKeyKey (Key.fromText . f)

-- |
toFREDKeyKey :: (a -> Key) -> ToFREDKeyFunction a
toFREDKeyKey f = ToFREDKeyText f (E.key . f)

-- | TODO: should this be exported?
toFREDKeyTextEnc :: (a -> Encoding' Key) -> ToFREDKeyFunction a
toFREDKeyTextEnc e = ToFREDKeyText tot e
 where
    -- TODO: dropAround is also used in stringEncoding, which is unfortunate atm
    tot = Key.fromText
        . T.dropAround (== '"')
        . T.decodeLatin1
        . L.toStrict
        . E.encodingToLazyByteString
        . e

instance Contravariant ToFREDKeyFunction where
    contramap = contramapToFREDKeyFunction

-- | Contravariant map, as 'ToFREDKeyFunction' is a contravariant functor.
contramapToFREDKeyFunction :: (b -> a) -> ToFREDKeyFunction a -> ToFREDKeyFunction b
contramapToFREDKeyFunction h x = case x of
    ToFREDKeyText  f g -> ToFREDKeyText (f . h) (g . h)
    ToFREDKeyValue f g -> ToFREDKeyValue (f . h) (g . h)

-- 'toFREDKey' for 'Generic' types.
-- Deriving is supported for enumeration types, i.e. the sums of nullary
-- constructors. The names of constructors will be used as keys for FRED
-- objects.
--
-- See also 'genericFromFREDKey'.
--
-- === __Example__
--
-- @
-- data Color = Red | Green | Blue
--   deriving 'Generic'
--
-- instance 'ToFREDKey' Color where
--   'toFREDKey' = 'genericToFREDKey' 'defaultFREDKeyOptions'
-- @
-- | Write the name of a nullary constructor as a key.
genericToFREDKey :: (Generic a, GToFREDKey (Rep a))
           => FREDKeyOptions -> ToFREDKeyFunction a
genericToFREDKey opts = toFREDKeyKey (Key.fromString . keyModifier opts . getConName . from)

-- | The generic representations that 'genericToFREDKey' accepts.
class    GetConName f => GToFREDKey f
instance GetConName f => GToFREDKey f

-------------------------------------------------------------------------------
-- Liftings of FromFRED and ToFRED to unary and binary type constructors
-------------------------------------------------------------------------------


-- | Lifting of the 'ToFRED' class to unary type constructors.
--
-- Instead of manually writing your 'ToFRED1' instance, there are two options
-- to do it automatically:
--
-- * "Data.Fred.TH" provides Template Haskell functions which will derive an
-- instance at compile time. The generated instance is optimized for your type
-- so it will probably be more efficient than the following option.
--
-- * The compiler can provide a default generic implementation for
-- 'toFRED1'.
--
-- To use the second, simply add a @deriving 'Generic1'@ clause to your
-- datatype and declare a 'ToFRED1' instance for your datatype without giving
-- definitions for 'liftToFRED' or 'liftToEncoding'.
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
-- instance 'ToFRED' a => 'ToFRED1' (Pair a)
-- @
--
-- If the default implementation doesn't give exactly the results you want,
-- you can customize the generic encoding with only a tiny amount of
-- effort, using 'genericLiftToFRED' and 'genericLiftToEncoding' with
-- your preferred 'Options':
--
-- @
-- customOptions = 'defaultOptions'
--                 { 'fieldLabelModifier' = 'map' 'Data.Char.toUpper'
--                 }
--
-- instance 'ToFRED' a => 'ToFRED1' (Pair a) where
--     'liftToFRED'     = 'genericLiftToFRED' customOptions
--     'liftToEncoding' = 'genericLiftToEncoding' customOptions
-- @
--
-- See also 'ToFRED'.
class ToFRED1 f where
    liftToFRED :: (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> f a -> Value

    default liftToFRED :: (Generic1 f, GToFRED' Value One (Rep1 f))
                       => (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> f a -> Value
    liftToFRED = genericLiftToFRED defaultOptions

    liftToFREDList :: (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> [f a] -> Value
    liftToFREDList o f g = listValue (liftToFRED o f g)

    liftToEncoding :: (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding) -> f a -> Encoding

    default liftToEncoding :: (Generic1 f, GToFRED' Encoding One (Rep1 f))
                           => (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding)
                           -> f a -> Encoding
    liftToEncoding = genericLiftToEncoding defaultOptions

    liftToEncodingList :: (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding) -> [f a] -> Encoding
    liftToEncodingList o f g = listEncoding (liftToEncoding o f g)

    liftOmitField :: (a -> Bool) -> f a -> Bool
    liftOmitField _ _ = False

instance (Generic1 f, GToFRED' Value One (Rep1 f), GToFRED' Encoding One (Rep1 f)) => ToFRED1 (Generically1 f) where
    liftToFRED :: forall a. (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> Generically1 f a -> Value
    liftToFRED = coerce (genericLiftToFRED defaultOptions :: (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> f a -> Value)

    liftToEncoding :: forall a. (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding) -> Generically1 f a -> Encoding
    liftToEncoding = coerce (genericLiftToEncoding defaultOptions :: (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding) -> f a -> Encoding)

-- | Lift the standard 'toFRED' function through the type constructor.
toFRED1 :: (ToFRED1 f, ToFRED a) => f a -> Value
toFRED1 = liftToFRED omitField toFRED toFREDList
{-# INLINE toFRED1 #-}

-- | Lift the standard 'toEncoding' function through the type constructor.
toEncoding1 :: (ToFRED1 f, ToFRED a) => f a -> Encoding
toEncoding1 = liftToEncoding omitField toEncoding toEncodingList
{-# INLINE toEncoding1 #-}

-- | 'omitField' for a type with a lifted instance.
omitField1 :: (ToFRED1 f, ToFRED a) => f a -> Bool
omitField1 = liftOmitField omitField

-- | Lifting of the 'ToFRED' class to binary type constructors.
--
-- Instead of manually writing your 'ToFRED2' instance, "Data.Fred.TH"
-- provides Template Haskell functions which will derive an instance at compile time.
--
-- The compiler cannot provide a default generic implementation for 'liftToFRED2',
-- unlike 'toFRED' and 'liftToFRED'.
class ToFRED2 f where
    liftToFRED2 :: (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> (b -> Bool) -> (b -> Value) -> ([b] -> Value) -> f a b -> Value
    liftToFREDList2 ::  (a -> Bool) -> (a -> Value) -> ([a] -> Value) -> (b -> Bool) -> (b -> Value) -> ([b] -> Value) -> [f a b] -> Value
    liftToFREDList2 oa fa ga ob fb gb = listValue (liftToFRED2 oa fa ga ob fb gb)

    liftToEncoding2 ::  (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding) -> (b -> Bool) -> (b -> Encoding) -> ([b] -> Encoding) -> f a b -> Encoding
    liftToEncodingList2 ::  (a -> Bool) -> (a -> Encoding) -> ([a] -> Encoding) -> (b -> Bool) -> (b -> Encoding) -> ([b] -> Encoding) -> [f a b] -> Encoding
    liftToEncodingList2 oa fa ga ob fb gb = listEncoding (liftToEncoding2 oa fa ga ob fb gb)

    liftOmitField2 :: (a -> Bool) -> (b -> Bool) -> f a b -> Bool
    liftOmitField2 _ _ _ = False

-- | Lift the standard 'toFRED' function through the type constructor.
toFRED2 :: (ToFRED2 f, ToFRED a, ToFRED b) => f a b -> Value
toFRED2 = liftToFRED2 omitField toFRED toFREDList omitField toFRED toFREDList
{-# INLINE toFRED2 #-}

-- | Lift the standard 'toEncoding' function through the type constructor.
toEncoding2 :: (ToFRED2 f, ToFRED a, ToFRED b) => f a b -> Encoding
toEncoding2 = liftToEncoding2 omitField toEncoding toEncodingList omitField toEncoding toEncodingList
{-# INLINE toEncoding2 #-}

-- | 'omitField' for a type with a lifted instance.
omitField2 :: (ToFRED2 f, ToFRED a, ToFRED b) => f a b -> Bool
omitField2 = liftOmitField2 omitField omitField
{-# INLINE omitField2 #-}

-------------------------------------------------------------------------------
-- Encoding functions
-------------------------------------------------------------------------------

-- | Helper function to use with 'liftToEncoding'.
-- Useful when writing own 'ToFRED1' instances.
--
-- @
-- newtype F a = F [a]
--
-- -- This instance encodes 'String' as an array of chars
-- instance 'ToFRED1' F where
--     'liftToFRED'     tj _ (F xs) = 'liftToFRED'     tj ('listValue'    tj) xs
--     'liftToEncoding' te _ (F xs) = 'liftToEncoding' te ('listEncoding' te) xs
--
-- instance 'Data.Fred.FromFRED.FromFRED1' F where
--     'Data.Fred.FromFRED.liftParseFRED' p _ v = F \<$\> 'Data.Fred.FromFRED.liftParseFRED' p ('Data.Fred.FromFRED.listParser' p) v
-- @
listEncoding :: (a -> Encoding) -> [a] -> Encoding
listEncoding = E.list
{-# INLINE listEncoding #-}

-- | Helper function to use with 'liftToFRED', see 'listEncoding'.
listValue :: (a -> Value) -> [a] -> Value
listValue f = Array . V.fromList . map f
{-# INLINE listValue #-}

-------------------------------------------------------------------------------
-- [] instances
-------------------------------------------------------------------------------

-- These are needed for key-class default definitions

instance ToFRED1 [] where
    liftToFRED _ _ to' = to'

    liftToEncoding _ _ to' = to'

instance (ToFRED a) => ToFRED [a] where
    {-# SPECIALIZE instance ToFRED String #-}
    {-# SPECIALIZE instance ToFRED [String] #-}
    {-# SPECIALIZE instance ToFRED [Array] #-}
    {-# SPECIALIZE instance ToFRED [Object] #-}

    toFRED = toFRED1

    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- Generic toFRED / toEncoding
-------------------------------------------------------------------------------

instance {-# OVERLAPPABLE #-} (GToFRED' enc arity a) => GToFRED' enc arity (M1 i c a) where
    -- Meta-information, which is not handled elsewhere, is ignored:
    gToFRED opts targs = gToFRED opts targs . unM1
    {-# INLINE gToFRED #-}

instance GToFRED' enc One Par1 where
    -- Direct occurrences of the last type parameter are encoded with the
    -- function passed in as an argument:
    gToFRED _opts (To1Args _ tj _) = tj . unPar1 -- TODO
    {-# INLINE gToFRED #-}

instance ( ConsToFRED enc arity a
         , AllNullary          (C1 c a) allNullary
         , SumToFRED enc arity (C1 c a) allNullary
         ) => GToFRED' enc arity (D1 d (C1 c a)) where
    -- The option 'tagSingleConstructors' determines whether to wrap
    -- a single-constructor type.
    gToFRED opts targs
        | tagSingleConstructors opts = (unTagged :: Tagged allNullary enc -> enc)
                                     . sumToFRED opts targs
                                     . unM1
        | otherwise = consToFRED opts targs . unM1 . unM1
    {-# INLINE gToFRED #-}

instance (ConsToFRED enc arity a) => GToFRED' enc arity (C1 c a) where
    -- Constructors need to be encoded differently depending on whether they're
    -- a record or not. This distinction is made by 'consToFRED':
    gToFRED opts targs = consToFRED opts targs . unM1
    {-# INLINE gToFRED #-}

instance ( AllNullary       (a :+: b) allNullary
         , SumToFRED  enc arity (a :+: b) allNullary
         ) => GToFRED' enc arity (a :+: b)
  where
    -- If all constructors of a sum datatype are nullary and the
    -- 'allNullaryToStringTag' option is set they are encoded to
    -- strings.  This distinction is made by 'sumToFRED':
    gToFRED opts targs = (unTagged :: Tagged allNullary enc -> enc)
                       . sumToFRED opts targs
    {-# INLINE gToFRED #-}

--------------------------------------------------------------------------------
-- Generic toFRED

-- Note: Refactoring 'ToFRED a' to 'ToFRED enc a' (and 'ToFRED1' similarly) is
-- possible but makes error messages a bit harder to understand for missing
-- instances.

instance GToFRED' Value arity V1 where
    -- Empty values do not exist, which makes the job of formatting them
    -- rather easy:
    gToFRED _ _ x = x `seq` error "case: V1"
    {-# INLINE gToFRED #-}

instance ToFRED a => GToFRED' Value arity (K1 i a) where
    -- Constant values are encoded using their ToFRED instance:
    gToFRED _opts _ = toFRED . unK1
    {-# INLINE gToFRED #-}

instance ToFRED1 f => GToFRED' Value One (Rec1 f) where
    -- Recursive occurrences of the last type parameter are encoded using their
    -- ToFRED1 instance:
    gToFRED _opts (To1Args o tj tjl) = liftToFRED o tj tjl . unRec1
    {-# INLINE gToFRED #-}

instance GToFRED' Value arity U1 where
    -- Empty constructors are encoded to an empty array:
    gToFRED _opts _ _ = emptyArray
    {-# INLINE gToFRED #-}

instance ( WriteProduct arity a, WriteProduct arity b
         , ProductSize        a, ProductSize        b
         ) => GToFRED' Value arity (a :*: b)
  where
    -- Products are encoded to an array. Here we allocate a mutable vector of
    -- the same size as the product and write the product's elements to it using
    -- 'writeProduct':
    gToFRED opts targs p =
        Array $ V.create $ do
          mv <- VM.unsafeNew lenProduct
          writeProduct opts targs mv 0 lenProduct p
          return mv
        where
          lenProduct = (unTagged2 :: Tagged2 (a :*: b) Int -> Int)
                       productSize
    {-# INLINE gToFRED #-}

instance ( ToFRED1 f
         , GToFRED' Value One g
         ) => GToFRED' Value One (f :.: g)
  where
    -- If an occurrence of the last type parameter is nested inside two
    -- composed types, it is encoded by using the outermost type's ToFRED1
    -- instance to generically encode the innermost type:
    gToFRED opts targs =
      let gtj = gToFRED opts targs in
      liftToFRED (const False) gtj (listValue gtj) . unComp1
    {-# INLINE gToFRED #-}

--------------------------------------------------------------------------------
-- Generic toEncoding

instance GToFRED' Encoding arity V1 where
    -- Empty values do not exist, which makes the job of formatting them
    -- rather easy:
    gToFRED _ _ x = case x of {}
    {-# INLINE gToFRED #-}

instance ToFRED a => GToFRED' Encoding arity (K1 i a) where
    -- Constant values are encoded using their ToFRED instance:
    gToFRED _opts _ = toEncoding . unK1
    {-# INLINE gToFRED #-}

instance ToFRED1 f => GToFRED' Encoding One (Rec1 f) where
    -- Recursive occurrences of the last type parameter are encoded using their
    -- ToEncoding1 instance:
    gToFRED _opts (To1Args o te tel) = liftToEncoding o te tel . unRec1
    {-# INLINE gToFRED #-}

instance GToFRED' Encoding arity U1 where
    -- Empty constructors are encoded to an empty array:
    gToFRED _opts _ _ = E.emptyArray_
    {-# INLINE gToFRED #-}

instance ( EncodeProduct  arity a
         , EncodeProduct  arity b
         ) => GToFRED' Encoding arity (a :*: b)
  where
    -- Products are encoded to an array. Here we allocate a mutable vector of
    -- the same size as the product and write the product's elements to it using
    -- 'encodeProduct':
    gToFRED opts targs p = E.list E.retagEncoding [encodeProduct opts targs p]
    {-# INLINE gToFRED #-}

instance ( ToFRED1 f
         , GToFRED' Encoding One g
         ) => GToFRED' Encoding One (f :.: g)
  where
    -- If an occurrence of the last type parameter is nested inside two
    -- composed types, it is encoded by using the outermost type's ToFRED1
    -- instance to generically encode the innermost type:
    gToFRED opts targs =
      let gte = gToFRED opts targs in
      liftToEncoding (const False) gte (listEncoding gte) . unComp1
    {-# INLINE gToFRED #-}

--------------------------------------------------------------------------------

class SumToFRED enc arity f allNullary where
    sumToFRED :: Options -> ToArgs enc arity a
              -> f a -> Tagged allNullary enc

instance ( GetConName f
         , IsString enc
         , TaggedObject                     enc arity f
         , SumToFRED' TaggedValue           enc arity f
         , SumToFRED' ObjectWithSingleField enc arity f
         , SumToFRED' TwoElemArray          enc arity f
         , SumToFRED' UntaggedValue         enc arity f
         ) => SumToFRED enc arity f True
  where
    sumToFRED opts targs
        | allNullaryToStringTag opts = Tagged . fromString
                                     . constructorTagModifier opts . getConName
        | otherwise = Tagged . nonAllNullarySumToFRED opts targs
    {-# INLINE sumToFRED #-}

instance ( TaggedObject                     enc arity f
 , SumToFRED' TaggedValue           enc arity f
         , SumToFRED' ObjectWithSingleField enc arity f
         , SumToFRED' TwoElemArray          enc arity f
         , SumToFRED' UntaggedValue         enc arity f
         ) => SumToFRED enc arity f False
  where
    sumToFRED opts targs = Tagged . nonAllNullarySumToFRED opts targs
    {-# INLINE sumToFRED #-}

nonAllNullarySumToFRED :: ( TaggedObject                     enc arity f
 , SumToFRED' TaggedValue           enc arity f
                          , SumToFRED' ObjectWithSingleField enc arity f
                          , SumToFRED' TwoElemArray          enc arity f
                          , SumToFRED' UntaggedValue         enc arity f
                          ) => Options -> ToArgs enc arity a
                            -> f a -> enc
nonAllNullarySumToFRED opts targs =
    case sumEncoding opts of

      TaggedValue           ->
        (unTagged :: Tagged TaggedValue enc -> enc)
          . sumToFRED' opts targs

      TaggedObject{..}      ->
        taggedObject opts targs (Key.fromString tagFieldName) (Key.fromString contentsFieldName)

      ObjectWithSingleField ->
        (unTagged :: Tagged ObjectWithSingleField enc -> enc)
          . sumToFRED' opts targs

      TwoElemArray          ->
        (unTagged :: Tagged TwoElemArray enc -> enc)
          . sumToFRED' opts targs

      UntaggedValue         ->
        (unTagged :: Tagged UntaggedValue enc -> enc)
          . sumToFRED' opts targs
{-# INLINE nonAllNullarySumToFRED #-}

--------------------------------------------------------------------------------


--------------------------------------------------------------------------------

class TaggedObject enc arity f where
    taggedObject :: Options -> ToArgs enc arity a
                 -> Key -> Key
                 -> f a -> enc

instance ( TaggedObject enc arity a
         , TaggedObject enc arity b
         ) => TaggedObject enc arity (a :+: b)
  where
    taggedObject opts targs tagFieldName contentsFieldName (L1 x) =
        taggedObject opts targs tagFieldName contentsFieldName x
    taggedObject opts targs tagFieldName contentsFieldName (R1 x) =
        taggedObject opts targs tagFieldName contentsFieldName x
    {-# INLINE taggedObject #-}

instance ( IsRecord                      a isRecord
         , TaggedObject' enc pairs arity a isRecord
         , FromPairs enc pairs
         , IsString enc
         , KeyValuePair enc pairs
         , Constructor c
         ) => TaggedObject enc arity (C1 c a)
  where
    taggedObject opts targs tagFieldName contentsFieldName =
      fromPairs . mappend tag . contents
      where
        tag = tagFieldName `pair`
          (fromString (constructorTagModifier opts (conName (undefined :: t c a p)))
            :: enc)
        contents =
          (unTagged :: Tagged isRecord pairs -> pairs) .
            taggedObject' opts targs contentsFieldName . unM1
    {-# INLINE taggedObject #-}

class TaggedObject' enc pairs arity f isRecord where
    taggedObject' :: Options -> ToArgs enc arity a
                  -> Key -> f a -> Tagged isRecord pairs

instance ( GToFRED' enc arity f
         , KeyValuePair enc pairs
         ) => TaggedObject' enc pairs arity f False
  where
    taggedObject' opts targs contentsFieldName =
        Tagged . (contentsFieldName `pair`) . gToFRED opts targs
    {-# INLINE taggedObject' #-}

instance {-# OVERLAPPING #-} Monoid pairs => TaggedObject' enc pairs arity U1 False where
    taggedObject' _ _ _ _ = Tagged mempty
    {-# INLINE taggedObject' #-}

instance ( RecordToPairs enc pairs arity f
         ) => TaggedObject' enc pairs arity f True
  where
    taggedObject' opts targs _ = Tagged . recordToPairs opts targs
    {-# INLINE taggedObject' #-}

--------------------------------------------------------------------------------

-- | Get the name of the constructor of a sum datatype.
class GetConName f where
    getConName :: f a -> String

instance (GetConName a, GetConName b) => GetConName (a :+: b) where
    getConName (L1 x) = getConName x
    getConName (R1 x) = getConName x
    {-# INLINE getConName #-}

instance (Constructor c) => GetConName (C1 c a) where
    getConName = conName
    {-# INLINE getConName #-}

-- For genericToFREDKey
instance GetConName a => GetConName (D1 d a) where
    getConName (M1 x) = getConName x
    {-# INLINE getConName #-}

--------------------------------------------------------------------------------

-- Reflection of SumEncoding variants

data TaggedValue
data ObjectWithSingleField
data TwoElemArray
data UntaggedValue

--------------------------------------------------------------------------------

class SumToFRED' s enc arity f where
    sumToFRED' :: Options -> ToArgs enc arity a
                    -> f a -> Tagged s enc

instance ( SumToFRED' s enc arity a
         , SumToFRED' s enc arity b
         ) => SumToFRED' s enc arity (a :+: b)
  where
    sumToFRED' opts targs (L1 x) = sumToFRED' opts targs x
    sumToFRED' opts targs (R1 x) = sumToFRED' opts targs x
    {-# INLINE sumToFRED' #-}

--------------------------------------------------------------------------------

instance ( TagContents enc arity a
         , FromTag enc
         , Constructor c
         ) => SumToFRED' TaggedValue enc arity (C1 c a)
  where
    sumToFRED' opts targs x = Tagged $ fromTag
        (T.pack $ constructorTagModifier opts $ conName (undefined :: t c a p))
        (tagContents opts targs (unM1 x))
    {-# INLINE sumToFRED' #-}

-- | A tag without metadata, for both results of an encoder.
class FromTag enc where
    fromTag :: Text -> Maybe enc -> enc

instance FromTag Value where
    fromTag name = Tag name KM.empty . fromMaybe Null

instance (a ~ Value) => FromTag (Encoding' a) where
    fromTag name = maybe (E.nullaryTag name) (E.tag name)

-- | The value of the tag of a constructor, if the constructor has fields.
class TagContents enc arity f where
    tagContents :: Options -> ToArgs enc arity a -> f a -> Maybe enc

instance {-# OVERLAPPING #-} TagContents enc arity U1 where
    tagContents _ _ _ = Nothing
    {-# INLINE tagContents #-}

instance ConsToFRED enc arity f => TagContents enc arity f where
    tagContents opts targs = Just . consToFRED opts targs
    {-# INLINE tagContents #-}

--------------------------------------------------------------------------------

instance ( GToFRED'    Value arity a
         , ConsToFRED Value arity a
         , Constructor c
         ) => SumToFRED' TwoElemArray Value arity (C1 c a) where
    sumToFRED' opts targs x = Tagged $ Array $ V.create $ do
      mv <- VM.unsafeNew 2
      VM.unsafeWrite mv 0 $ String $ T.pack $ constructorTagModifier opts
                                   $ conName (undefined :: t c a p)
      VM.unsafeWrite mv 1 $ gToFRED opts targs x
      return mv
    {-# INLINE sumToFRED' #-}

--------------------------------------------------------------------------------

instance ( GToFRED'    Encoding arity a
         , ConsToFRED Encoding arity a
         , Constructor c
         ) => SumToFRED' TwoElemArray Encoding arity (C1 c a)
  where
    sumToFRED' opts targs x = Tagged $ E.list id
      [ toEncoding (constructorTagModifier opts (conName (undefined :: t c a p)))
      , gToFRED opts targs x
      ]
    {-# INLINE sumToFRED' #-}

--------------------------------------------------------------------------------

class ConsToFRED enc arity f where
    consToFRED :: Options -> ToArgs enc arity a
               -> f a -> enc

class ConsToFRED' enc arity f isRecord where
    consToFRED'     :: Options -> ToArgs enc arity a
                    -> f a -> Tagged isRecord enc

instance ( IsRecord                f isRecord
         , ConsToFRED'   enc arity f isRecord
         ) => ConsToFRED enc arity f
  where
    consToFRED opts targs =
        (unTagged :: Tagged isRecord enc -> enc)
      . consToFRED' opts targs
    {-# INLINE consToFRED #-}

instance {-# OVERLAPPING #-}
         ( RecordToPairs enc pairs arity (S1 s f)
         , FromPairs enc pairs
         , GToFRED' enc arity f
         ) => ConsToFRED' enc arity (S1 s f) True
  where
    consToFRED' opts targs
      | unwrapUnaryRecords opts = Tagged . gToFRED opts targs
      | otherwise = Tagged . fromPairs . recordToPairs opts targs
    {-# INLINE consToFRED' #-}

instance ( RecordToPairs enc pairs arity f
         , FromPairs enc pairs
         ) => ConsToFRED' enc arity f True
  where
    consToFRED' opts targs = Tagged . fromPairs . recordToPairs opts targs
    {-# INLINE consToFRED' #-}

instance GToFRED' enc arity f => ConsToFRED' enc arity f False where
    consToFRED' opts targs = Tagged . gToFRED opts targs
    {-# INLINE consToFRED' #-}

--------------------------------------------------------------------------------

class RecordToPairs enc pairs arity f where
    -- 1st element: whole thing
    -- 2nd element: in case the record has only 1 field, just the value
    --              of the field (without the key); 'Nothing' otherwise
    recordToPairs :: Options -> ToArgs enc arity a
                  -> f a -> pairs

instance ( Monoid pairs
         , RecordToPairs enc pairs arity a
         , RecordToPairs enc pairs arity b
         ) => RecordToPairs enc pairs arity (a :*: b)
  where
    recordToPairs opts (targs :: ToArgs enc arity p) (a :*: b) =
        pairsOf a `mappend` pairsOf b
      where
        pairsOf :: (RecordToPairs enc pairs arity f) => f p -> pairs
        pairsOf = recordToPairs opts targs
    {-# INLINE recordToPairs #-}

instance ( Selector s
         , GToFRED' enc arity (K1 i t)
         , KeyValuePair enc pairs
         , ToFRED t
         ) => RecordToPairs enc pairs arity (S1 s (K1 i t))
  where
    recordToPairs opts targs m1
      | omitNothingFields opts
      , omitField (unK1 $ unM1 m1 :: t)
      = mempty

      | otherwise =
        let key   = Key.fromString $ fieldLabelModifier opts (selName m1)
            value = gToFRED opts targs (unM1 m1)
         in key `pair` value
    {-# INLINE recordToPairs #-}

instance ( Selector s
         , GToFRED' enc One (Rec1 f)
         , KeyValuePair enc pairs
         , ToFRED1 f
         ) => RecordToPairs enc pairs One (S1 s (Rec1 f))
  where
    recordToPairs opts targs@(To1Args o _ _) m1
      | omitNothingFields opts
      , liftOmitField o $ unRec1 $ unM1 m1
      = mempty

      | otherwise =
        let key   = Key.fromString $ fieldLabelModifier opts (selName m1)
            value = gToFRED opts targs (unM1 m1)
            in key `pair` value
    {-# INLINE recordToPairs #-}

instance ( Selector s
         , GToFRED' enc One Par1
         , KeyValuePair enc pairs
         ) => RecordToPairs enc pairs One (S1 s Par1)
  where
    recordToPairs opts targs@(To1Args o _ _) m1
      | omitNothingFields opts
      , o (unPar1 (unM1 m1))
      = mempty

      | otherwise =
        let key   = Key.fromString $ fieldLabelModifier opts (selName m1)
            value = gToFRED opts targs (unM1 m1)
          in key `pair` value
    {-# INLINE recordToPairs #-}

--------------------------------------------------------------------------------

class WriteProduct arity f where
    writeProduct :: Options
                 -> ToArgs Value arity a
                 -> VM.MVector s Value
                 -> Int -- ^ index
                 -> Int -- ^ length
                 -> f a
                 -> ST s ()

instance ( WriteProduct arity a
         , WriteProduct arity b
         ) => WriteProduct arity (a :*: b) where
    writeProduct opts targs mv ix len (a :*: b) = do
      writeProduct opts targs mv ix  lenL a
      writeProduct opts targs mv ixR lenR b
        where
          lenL = len `unsafeShiftR` 1
          lenR = len - lenL
          ixR  = ix  + lenL
    {-# INLINE writeProduct #-}

instance {-# OVERLAPPABLE #-} (GToFRED' Value arity a) => WriteProduct arity a where
    writeProduct opts targs mv ix _ =
      VM.unsafeWrite mv ix . gToFRED opts targs
    {-# INLINE writeProduct #-}

--------------------------------------------------------------------------------

class EncodeProduct arity f where
    encodeProduct :: Options -> ToArgs Encoding arity a
                  -> f a -> Encoding' E.InArray

instance ( EncodeProduct    arity a
         , EncodeProduct    arity b
         ) => EncodeProduct arity (a :*: b) where
    encodeProduct opts targs (a :*: b) | omitNothingFields opts =
        E.econcat $ intersperse E.comma $
        filter (not . E.nullEncoding)
        [encodeProduct opts targs a, encodeProduct opts targs b]
    encodeProduct opts targs (a :*: b) =
      encodeProduct opts targs a >*<
      encodeProduct opts targs b
    {-# INLINE encodeProduct #-}

instance {-# OVERLAPPABLE #-} (GToFRED' Encoding arity a) => EncodeProduct arity a where
    encodeProduct opts targs a = E.retagEncoding $ gToFRED opts targs a
    {-# INLINE encodeProduct #-}

--------------------------------------------------------------------------------

instance ( GToFRED'   enc arity a
         , ConsToFRED enc arity a
         , FromPairs  enc pairs
         , KeyValuePair  enc pairs
         , Constructor c
         ) => SumToFRED' ObjectWithSingleField enc arity (C1 c a)
  where
    sumToFRED' opts targs =
      Tagged . fromPairs . (typ `pair`) . gToFRED opts targs
        where
          typ = Key.fromString $ constructorTagModifier opts $
                         conName (undefined :: t c a p)
    {-# INLINE sumToFRED' #-}

--------------------------------------------------------------------------------

instance {-# OVERLAPPABLE #-}
    ( ConsToFRED enc arity a
    ) => SumToFRED' UntaggedValue enc arity (C1 c a)
  where
    sumToFRED' opts targs = Tagged . gToFRED opts targs
    {-# INLINE sumToFRED' #-}

instance {-# OVERLAPPING #-}
    ( Constructor c
    , IsString enc
    ) => SumToFRED' UntaggedValue enc arity (C1 c U1)
  where
    sumToFRED' opts _ _ = Tagged . fromString $
        constructorTagModifier opts $ conName (undefined :: t c U1 p)
    {-# INLINE sumToFRED' #-}

-------------------------------------------------------------------------------
-- Instances
-------------------------------------------------------------------------------

-------------------------------------------------------------------------------
-- base
-------------------------------------------------------------------------------

instance ToFRED2 Const where
    liftToFRED2 _ t _ _ _ _ (Const x) = t x
    liftToEncoding2 _ t _ _ _ _ (Const x) = t x
    liftOmitField2 o _ (Const x) = o x

instance ToFRED a => ToFRED1 (Const a) where
    liftToFRED _ _ _ (Const x) = toFRED x
    liftToEncoding _ _ _ (Const x) = toEncoding x
    liftOmitField _ (Const x) = omitField x

instance ToFRED a => ToFRED (Const a b) where
    toFRED (Const x) = toFRED x
    toEncoding (Const x) = toEncoding x
    omitField (Const x) = omitField x

instance (ToFRED a, ToFREDKey a) => ToFREDKey (Const a b) where
    toFREDKey = contramap getConst toFREDKey


instance ToFRED1 Maybe where
    liftToFRED _ t _ (Just a) = t a
    liftToFRED _ _  _ Nothing  = Null

    liftToEncoding _ t _ (Just a) = t a
    liftToEncoding _ _  _ Nothing  = E.null_

    liftOmitField _ = isNothing

instance (ToFRED a) => ToFRED (Maybe a) where
    toFRED = toFRED1
    omitField = omitField1
    toEncoding = toEncoding1


instance ToFRED2 Either where
    liftToFRED2 _  toA _ _ _toB _ (Left a)  = Object $ KM.singleton "Left"  (toA a)
    liftToFRED2 _ _toA _ _  toB _ (Right b) = Object $ KM.singleton "Right" (toB b)

    liftToEncoding2 _  toA _ _ _toB _ (Left a) = E.pairs $ E.pair "Left" $ toA a
    liftToEncoding2 _ _toA _ _ toB _ (Right b) = E.pairs $ E.pair "Right" $ toB b

instance (ToFRED a) => ToFRED1 (Either a) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b) => ToFRED (Either a b) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance ToFRED Void where
    toFRED = absurd
    toEncoding = absurd

instance ToFREDKey Void where
    toFREDKey = ToFREDKeyText absurd absurd

instance ToFRED Bool where
    toFRED = Bool
    toEncoding = E.bool

instance ToFREDKey Bool where
    toFREDKey = toFREDKeyText $ \x -> if x then "true" else "false"


instance ToFRED Ordering where
  toFRED     = toFRED     . orderingToText
  toEncoding = toEncoding . orderingToText

orderingToText :: Ordering -> T.Text
orderingToText o = case o of
                     LT -> "LT"
                     EQ -> "EQ"
                     GT -> "GT"

instance ToFRED () where
    toFRED _ = emptyArray
    toEncoding _ = emptyArray_
    omitField _ = True


instance ToFRED Char where
    toFRED = String . T.singleton
    toFREDList = String . T.pack

    toEncoding = E.string . (:[])
    toEncodingList = E.string


instance ToFRED Double where
    toFRED = realFloatToFRED
    toEncoding = E.double

instance ToFREDKey Double where
    toFREDKey = toFREDKeyTextEnc E.doubleText

instance ToFRED Float where
    toFRED = realFloatToFRED
    toEncoding = E.float

instance ToFREDKey Float where
    toFREDKey = toFREDKeyTextEnc E.floatText


instance (ToFRED a, Integral a) => ToFRED (Ratio a) where
    toFRED r = object [ "numerator"   .= numerator   r
                      , "denominator" .= denominator r
                      ]

    toEncoding r = E.pairs $
        "numerator" .= numerator r <>
        "denominator" .= denominator r

-- | A complex number @x+iy@ is encoded as an array @[x, y]@.
instance ToFRED a => ToFRED (Complex a) where
    toFRED (i :+ q) = Array $ V.create $ do
        mv <- VM.unsafeNew 2
        VM.unsafeWrite mv 0 (toFRED i)
        VM.unsafeWrite mv 1 (toFRED q)
        return mv
    toEncoding (i :+ q) = E.list id
        [ toEncoding i
        , toEncoding q
        ]

instance HasResolution a => ToFRED (Fixed a) where
    toFRED = Number . realToFrac
    toEncoding = E.scientific . realToFrac

instance HasResolution a => ToFREDKey (Fixed a) where
    toFREDKey = toFREDKeyTextEnc (E.scientificText . realToFrac)

instance ToFRED Int where
    toFRED = Number . fromIntegral
    toEncoding = E.int

instance ToFREDKey Int where
    toFREDKey = toFREDKeyTextEnc E.intText


instance ToFRED Integer where
    toFRED = Number . fromInteger
    toEncoding = E.integer

instance ToFREDKey Integer where
    toFREDKey = toFREDKeyTextEnc E.integerText


instance ToFRED Natural where
    toFRED = toFRED . toInteger
    toEncoding = toEncoding . toInteger

instance ToFREDKey Natural where
    toFREDKey = toFREDKeyTextEnc (E.integerText . toInteger)


instance ToFRED Int8 where
    toFRED = Number . fromIntegral
    toEncoding = E.int8

instance ToFREDKey Int8 where
    toFREDKey = toFREDKeyTextEnc E.int8Text


instance ToFRED Int16 where
    toFRED = Number . fromIntegral
    toEncoding = E.int16

instance ToFREDKey Int16 where
    toFREDKey = toFREDKeyTextEnc E.int16Text


instance ToFRED Int32 where
    toFRED = Number . fromIntegral
    toEncoding = E.int32

instance ToFREDKey Int32 where
    toFREDKey = toFREDKeyTextEnc E.int32Text


instance ToFRED Int64 where
    toFRED = Number . fromIntegral
    toEncoding = E.int64

instance ToFREDKey Int64 where
    toFREDKey = toFREDKeyTextEnc E.int64Text

instance ToFRED Word where
    toFRED = Number . fromIntegral
    toEncoding = E.word

instance ToFREDKey Word where
    toFREDKey = toFREDKeyTextEnc E.wordText


instance ToFRED Word8 where
    toFRED = Number . fromIntegral
    toEncoding = E.word8

instance ToFREDKey Word8 where
    toFREDKey = toFREDKeyTextEnc E.word8Text


instance ToFRED Word16 where
    toFRED = Number . fromIntegral
    toEncoding = E.word16

instance ToFREDKey Word16 where
    toFREDKey = toFREDKeyTextEnc E.word16Text


instance ToFRED Word32 where
    toFRED = Number . fromIntegral
    toEncoding = E.word32

instance ToFREDKey Word32 where
    toFREDKey = toFREDKeyTextEnc E.word32Text


instance ToFRED Word64 where
    toFRED = Number . fromIntegral
    toEncoding = E.word64

instance ToFREDKey Word64 where
    toFREDKey = toFREDKeyTextEnc E.word64Text

instance ToFRED CTime where
    toFRED (CTime i) = toFRED i
    toEncoding (CTime i) = toEncoding i

instance ToFRED Text where
    toFRED = String
    toEncoding = E.text

instance ToFREDKey Text where
    toFREDKey = toFREDKeyText id

instance ToFRED LT.Text where
    toFRED = String . LT.toStrict
    toEncoding = E.lazyText

instance ToFREDKey LT.Text where
    toFREDKey = toFREDKeyText LT.toStrict

instance ToFRED ST.ShortText where
    toFRED = String . ST.toText
    toEncoding = E.shortText

instance ToFREDKey ST.ShortText where
    toFREDKey = ToFREDKeyText Key.fromShortText E.shortText


instance ToFRED Version where
    toFRED = toFRED . showVersion
    toEncoding = toEncoding . showVersion

instance ToFREDKey Version where
    toFREDKey = toFREDKeyKey (Key.fromString . showVersion)

-------------------------------------------------------------------------------
-- semigroups NonEmpty
-------------------------------------------------------------------------------

instance ToFRED1 NonEmpty where
    liftToFRED _ t _ = listValue t . NE.toList
    liftToEncoding _ t _ = listEncoding t . NE.toList

instance (ToFRED a) => ToFRED (NonEmpty a) where
    toFRED = toFRED1
    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- scientific
-------------------------------------------------------------------------------

instance ToFRED Scientific where
    toFRED = Number
    toEncoding = E.scientific

instance ToFREDKey Scientific where
    toFREDKey = toFREDKeyTextEnc E.scientificText

-------------------------------------------------------------------------------
-- DList
-------------------------------------------------------------------------------

instance ToFRED1 DList.DList where
    liftToFRED _ t _ = listValue t . toList
    liftToEncoding _ t _ = listEncoding t . toList

instance (ToFRED a) => ToFRED (DList.DList a) where
    toFRED = toFRED1
    toEncoding = toEncoding1

instance ToFRED1 DNE.DNonEmpty where
    liftToFRED _ t _ = listValue t . DNE.toList
    liftToEncoding _ t _ = listEncoding t . DNE.toList

instance (ToFRED a) => ToFRED (DNE.DNonEmpty a) where
    toFRED = toFRED1
    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- OneTuple
-------------------------------------------------------------------------------

getSolo :: Solo a -> a
getSolo (MkSolo a) = a

instance ToFRED1 Solo where
    liftToFRED _ t _ (MkSolo a) = t a
    liftToFREDList _ _ tl xs = tl (map getSolo xs)

    liftToEncoding _ t _ (MkSolo a) = t a
    liftToEncodingList _ _ tl xs = tl (map getSolo xs)

instance (ToFRED a) => ToFRED (Solo a) where
    toFRED = toFRED1
    toFREDList = liftToFREDList omitField toFRED toFREDList

    toEncoding = toEncoding1
    toEncodingList = liftToEncodingList omitField toEncoding toEncodingList

instance (ToFREDKey a) => ToFREDKey (Solo a) where
    toFREDKey = contramapToFREDKeyFunction getSolo toFREDKey
    toFREDKeyList = contramapToFREDKeyFunction (map getSolo) toFREDKeyList

-------------------------------------------------------------------------------
-- transformers - Functors
-------------------------------------------------------------------------------

instance ToFRED1 Identity where
    liftToFRED _ t _ (Identity a) = t a
    liftToFREDList _ _ tl xs = tl (map runIdentity xs)

    liftToEncoding _ t _ (Identity a) = t a
    liftToEncodingList _ _ tl xs = tl (map runIdentity xs)

    liftOmitField o (Identity a) = o a

deriving via (a :: Type) instance ToFRED a => ToFRED (Identity a)

instance (ToFREDKey a) => ToFREDKey (Identity a) where
    toFREDKey = contramapToFREDKeyFunction runIdentity toFREDKey
    toFREDKeyList = contramapToFREDKeyFunction (map runIdentity) toFREDKeyList


instance (ToFRED1 f, ToFRED1 g) => ToFRED1 (Compose f g) where
    liftToFRED o tv tvl (Compose x) = liftToFRED (liftOmitField o) g gl x
      where
        g = liftToFRED o tv tvl
        gl = liftToFREDList o tv tvl

    liftToFREDList o te tel xs = liftToFREDList (liftOmitField o) g gl (map getCompose xs)
      where
        g = liftToFRED o te tel
        gl = liftToFREDList o te tel

    liftToEncoding o te tel (Compose x) = liftToEncoding (liftOmitField o) g gl x
      where
        g = liftToEncoding o te tel
        gl = liftToEncodingList o te tel

    liftToEncodingList o te tel xs = liftToEncodingList (liftOmitField o) g gl (map getCompose xs)
      where
        g = liftToEncoding o te tel
        gl = liftToEncodingList o te tel

    liftOmitField o (Compose xs)= liftOmitField (liftOmitField o) xs

instance (ToFRED1 f, ToFRED1 g, ToFRED a) => ToFRED (Compose f g a) where
    toFRED = toFRED1
    toFREDList = liftToFREDList omitField toFRED toFREDList
    toEncoding = toEncoding1
    toEncodingList = liftToEncodingList omitField toEncoding toEncodingList
    omitField = omitField1

instance (ToFRED1 f, ToFRED1 g) => ToFRED1 (Product f g) where
    liftToFRED o tv tvl (Pair x y) = liftToFRED2 (liftOmitField o) tx txl (liftOmitField o) ty tyl (x, y)
      where
        tx = liftToFRED o tv tvl
        txl = liftToFREDList o tv tvl
        ty = liftToFRED o tv tvl
        tyl = liftToFREDList o tv tvl

    liftToEncoding o te tel (Pair x y) = liftToEncoding2 (liftOmitField o) tx txl (liftOmitField o) ty tyl (x, y)
      where
        tx = liftToEncoding o te tel
        txl = liftToEncodingList o te tel
        ty = liftToEncoding o te tel
        tyl = liftToEncodingList o te tel

instance (ToFRED1 f, ToFRED1 g, ToFRED a) => ToFRED (Product f g a) where
    toFRED = toFRED1
    toEncoding = toEncoding1

instance (ToFRED1 f, ToFRED1 g) => ToFRED1 (Sum f g) where
    liftToFRED o tv tvl (InL x) = Object $ KM.singleton "InL" (liftToFRED o tv tvl x)
    liftToFRED o tv tvl (InR y) = Object $ KM.singleton "InR" (liftToFRED o tv tvl y)

    liftToEncoding o te tel (InL x) = E.pairs $ E.pair "InL" $ liftToEncoding o te tel x
    liftToEncoding o te tel (InR y) = E.pairs $ E.pair "InR" $ liftToEncoding o te tel y

instance (ToFRED1 f, ToFRED1 g, ToFRED a) => ToFRED (Sum f g a) where
    toFRED = toFRED1
    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- containers
-------------------------------------------------------------------------------

instance ToFRED1 Seq.Seq where
    liftToFRED _ t _ = listValue t . toList
    liftToEncoding _ t _ = listEncoding t . toList

instance (ToFRED a) => ToFRED (Seq.Seq a) where
    toFRED = toFRED1
    toEncoding = toEncoding1


instance ToFRED1 Set.Set where
    liftToFRED _ t _ = listValue t . Set.toList
    liftToEncoding _ t _ = listEncoding t . Set.toList

instance (ToFRED a) => ToFRED (Set.Set a) where
    toFRED = toFRED1
    toEncoding = toEncoding1


instance ToFRED IntSet.IntSet where
    toFRED = toFRED . IntSet.toList
    toEncoding = toEncoding . IntSet.toList

instance ToFRED1 IntMap.IntMap where
    liftToFRED o t tol = liftToFRED (liftOmitField o) to' tol' . IntMap.toList
      where
        to'  = liftToFRED2     omitField toFRED toFREDList o t tol
        tol' = liftToFREDList2 omitField toFRED toFREDList o t tol

    liftToEncoding o t tol = liftToEncoding (liftOmitField o) to' tol' . IntMap.toList
      where
        to'  = liftToEncoding2     omitField toEncoding toEncodingList o t tol
        tol' = liftToEncodingList2 omitField toEncoding toEncodingList o t tol

instance ToFRED a => ToFRED (IntMap.IntMap a) where
    toFRED = toFRED1
    toEncoding = toEncoding1


instance ToFREDKey k => ToFRED1 (M.Map k) where
    liftToFRED _ g _ = case toFREDKey of
        ToFREDKeyText f _ -> Object . KM.fromMap . mapKeyValO f g
        ToFREDKeyValue  f _ -> Array . V.fromList . map (toFREDPair f g) . M.toList

    liftToEncoding _ g _ = case toFREDKey of
        ToFREDKeyText _ f -> dict f g M.foldrWithKey
        ToFREDKeyValue _ f -> listEncoding (pairEncoding f) . M.toList
      where
        pairEncoding f (a, b) = E.list id [f a, g b]


instance (ToFRED v, ToFREDKey k) => ToFRED (M.Map k v) where
    toFRED = toFRED1
    toEncoding = toEncoding1


instance ToFRED1 Tree.Tree where
    liftToFRED o t tol = go
      where
        go (Tree.Node root branches) =
            liftToFRED2 o t tol (const False) to' tol' (root, branches)

        to' = liftToFRED (const False) go (listValue go)
        tol' = liftToFREDList (const False) go (listValue go)

    liftToEncoding o t tol = go
      where
        go (Tree.Node root branches) =
            liftToEncoding2 o t tol (const False) to' tol' (root, branches)

        to' = liftToEncoding (const False) go (listEncoding go)
        tol' = liftToEncodingList (const False) go (listEncoding go)

instance (ToFRED v) => ToFRED (Tree.Tree v) where
    toFRED = toFRED1
    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- uuid
-------------------------------------------------------------------------------

instance ToFRED UUID.UUID where
    toFRED = toFRED . UUID.toText
    toEncoding = E.unsafeToEncoding . EB.quote . B.byteString . UUID.toASCIIBytes

instance ToFREDKey UUID.UUID where
    toFREDKey = ToFREDKeyText (Key.fromText . UUID.toText) $
        E.unsafeToEncoding . EB.quote . B.byteString . UUID.toASCIIBytes

-------------------------------------------------------------------------------
-- vector
-------------------------------------------------------------------------------

instance ToFRED1 Vector where
    liftToFRED _ t _ = Array . V.map t
    liftToEncoding _ t _ =  listEncoding t . V.toList

instance (ToFRED a) => ToFRED (Vector a) where
    {-# SPECIALIZE instance ToFRED Array #-}

    toFRED = toFRED1
    toEncoding = toEncoding1

encodeVector :: (ToFRED a, VG.Vector v a) => v a -> Encoding
encodeVector = listEncoding toEncoding . VG.toList
{-# INLINE encodeVector #-}

vectorToFRED :: (VG.Vector v a, ToFRED a) => v a -> Value
vectorToFRED = Array . V.map toFRED . V.convert
{-# INLINE vectorToFRED #-}

instance (Storable a, ToFRED a) => ToFRED (VS.Vector a) where
    toFRED = vectorToFRED
    toEncoding = encodeVector


instance (VP.Prim a, ToFRED a) => ToFRED (VP.Vector a) where
    toFRED = vectorToFRED
    toEncoding = encodeVector


instance (VG.Vector VU.Vector a, ToFRED a) => ToFRED (VU.Vector a) where
    toFRED = vectorToFRED
    toEncoding = encodeVector

-------------------------------------------------------------------------------
-- unordered-containers
-------------------------------------------------------------------------------

instance ToFRED1 HashSet.HashSet where
    liftToFRED _ t _ = listValue t . HashSet.toList
    liftToEncoding _ t _ = listEncoding t . HashSet.toList

instance (ToFRED a) => ToFRED (HashSet.HashSet a) where
    toFRED = toFRED1
    toEncoding = toEncoding1


instance ToFREDKey k => ToFRED1 (H.HashMap k) where
    liftToFRED _ g _ = case toFREDKey of
        ToFREDKeyText f _ -> Object . KM.fromHashMap . mapKeyVal f g
        ToFREDKeyValue f _
          -> Array . V.fromList . map (toFREDPair f g) . H.toList

    -- liftToEncoding :: forall a. (a -> Encoding) -> ([a] -> Encoding) -> KM.HashMap k a -> Encoding
    liftToEncoding _ g _ = case toFREDKey of
        ToFREDKeyText _ f -> dict f g H.foldrWithKey
        ToFREDKeyValue _ f -> listEncoding (pairEncoding f) . H.toList
      where
        pairEncoding f (a, b) = E.list id [f a, g b]

instance (ToFRED v, ToFREDKey k) => ToFRED (H.HashMap k v) where
    toFRED = toFRED1
    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- Data.Fred.KeyMap
-------------------------------------------------------------------------------

instance ToFRED1 KM.KeyMap where
    liftToFRED _ g _ = Object . fmap g
    liftToEncoding _ g _ = dict E.key g KM.foldrWithKey

instance (ToFRED v) => ToFRED (KM.KeyMap v) where
    {-# SPECIALIZE instance ToFRED Object #-}

    toFRED = toFRED1
    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- aeson
-------------------------------------------------------------------------------

instance ToFRED Key where
    toFRED = toFRED . Key.toText
    toEncoding = E.key

instance ToFREDKey Key where
    toFREDKey = ToFREDKeyText id E.key

instance ToFRED Value where
    toFRED a = a
    toEncoding = E.value

-- | Written in base64: @#\"aGk=\"@.
instance ToFRED BS.ByteString where
    toFRED = Bytes
    toEncoding = E.bytes

instance ToFRED L.ByteString where
    toFRED = toFRED . L.toStrict
    toEncoding = toEncoding . L.toStrict

instance ToFRED ShortByteString where
    toFRED = toFRED . fromShort
    toEncoding = toEncoding . fromShort

instance ToFRED NonFinite where
    toFRED = NonFinite
    toEncoding = E.nonFinite

instance ToFRED Temporal where
    toFRED t = case t of
        Date x           -> toFRED x
        Time x           -> toFRED x
        LocalDateTime x  -> toFRED x
        OffsetDateTime x -> toFRED x
    toEncoding t = case t of
        Date x           -> toEncoding x
        Time x           -> toEncoding x
        LocalDateTime x  -> toEncoding x
        OffsetDateTime x -> toEncoding x

instance ToFRED DotNetTime where
    toFRED = toFRED . dotNetTime

    toEncoding = toEncoding . dotNetTime

dotNetTime :: DotNetTime -> String
dotNetTime (DotNetTime t) = secs ++ formatMillis t ++ ")/"
  where secs  = formatTime defaultTimeLocale "/Date(%s" t

formatMillis :: (FormatTime t) => t -> String
formatMillis = take 3 . formatTime defaultTimeLocale "%q"

-------------------------------------------------------------------------------
-- primitive
-------------------------------------------------------------------------------

instance ToFRED a => ToFRED (PM.Array a) where
  -- note: we could do better than this if vector exposed the data
  -- constructor in Data.Vector.
  toFRED = toFRED . Exts.toList
  toEncoding = toEncoding . Exts.toList

instance ToFRED a => ToFRED (PM.SmallArray a) where
  toFRED = toFRED . Exts.toList
  toEncoding = toEncoding . Exts.toList

instance (PM.Prim a,ToFRED a) => ToFRED (PM.PrimArray a) where
  toFRED = toFRED . Exts.toList
  toEncoding = toEncoding . Exts.toList

-------------------------------------------------------------------------------
-- time
-------------------------------------------------------------------------------

-- | Written as a literal of FRED, without quotes: @2026-12-18@. The same goes
-- for the other types with a date or a time. A value that no literal denotes
-- (a year before 0 or after 9999, an offset of a day or more) is a string, as
-- in @aeson@.
instance ToFRED Day where
    toFRED t   = temporalOr (E.dayText t) (Date t)
    toEncoding = E.day

instance ToFREDKey Day where
    toFREDKey = toFREDKeyTextEnc E.dayText

instance ToFRED Month where
    toFRED     = stringEncoding . E.month
    toEncoding = E.month

instance ToFREDKey Month where
    toFREDKey = toFREDKeyTextEnc E.month

instance ToFRED Quarter where
    toFRED     = stringEncoding . E.quarter
    toEncoding = E.quarter

instance ToFREDKey Quarter where
    toFREDKey = toFREDKeyTextEnc E.quarter

instance ToFRED TimeOfDay where
    toFRED t   = temporalOr (E.timeOfDayText t) (Time t)
    toEncoding = E.timeOfDay

instance ToFREDKey TimeOfDay where
    toFREDKey = toFREDKeyTextEnc E.timeOfDayText


instance ToFRED LocalTime where
    toFRED t   = temporalOr (E.localTimeText t) (LocalDateTime t)
    toEncoding = E.localTime

instance ToFREDKey LocalTime where
    toFREDKey = toFREDKeyTextEnc E.localTimeText


instance ToFRED ZonedTime where
    toFRED t   = temporalOr (E.zonedTimeText t) (OffsetDateTime t)
    toEncoding = E.zonedTime

instance ToFREDKey ZonedTime where
    toFREDKey = toFREDKeyTextEnc E.zonedTimeText


instance ToFRED UTCTime where
    toFRED t   = temporalOr (E.utcTimeText t) (OffsetDateTime (utcToZonedTime utc t))
    toEncoding = E.utcTime

instance ToFREDKey UTCTime where
    toFREDKey = toFREDKeyTextEnc E.utcTimeText

-- | The value of a date or time, or its text if FRED has no literal for it.
temporalOr :: Encoding' Text -> Temporal -> Value
temporalOr text t
    | EB.hasLiteral t = Temporal t
    | otherwise       = stringEncoding text

-- | Encode something to a FRED string.
stringEncoding :: Encoding' Text -> Value
stringEncoding = String
    . T.dropAround (== '"')
    . T.decodeLatin1
    . L.toStrict
    . E.encodingToLazyByteString
{-# INLINE stringEncoding #-}


instance ToFRED NominalDiffTime where
    toFRED = Number . realToFrac
    toEncoding = E.scientific . realToFrac


instance ToFRED DiffTime where
    toFRED = Number . realToFrac
    toEncoding = E.scientific . realToFrac

-- | Encoded as number
instance ToFRED SystemTime where
    toFRED (MkSystemTime secs nsecs) =
        toFRED (fromIntegral secs + fromIntegral nsecs / 1000000000 :: Nano)
    toEncoding (MkSystemTime secs nsecs) =
        toEncoding (fromIntegral secs + fromIntegral nsecs / 1000000000 :: Nano)

instance ToFRED CalendarDiffTime where
    toFRED (CalendarDiffTime m nt) = object
        [ "months" .= m
        , "time" .= nt
        ]
    toEncoding (CalendarDiffTime m nt) = E.pairs
        ("months" .= m <> "time" .= nt)

instance ToFRED CalendarDiffDays where
    toFRED (CalendarDiffDays m d) = object
        [ "months" .= m
        , "days" .= d
        ]
    toEncoding (CalendarDiffDays m d) = E.pairs
        ("months" .= m <> "days" .= d)

instance ToFRED DayOfWeek where
    toFRED Monday    = "monday"
    toFRED Tuesday   = "tuesday"
    toFRED Wednesday = "wednesday"
    toFRED Thursday  = "thursday"
    toFRED Friday    = "friday"
    toFRED Saturday  = "saturday"
    toFRED Sunday    = "sunday"

    toEncoding = toEncodingDayOfWeek

toEncodingDayOfWeek :: DayOfWeek -> E.Encoding' a
toEncodingDayOfWeek Monday    = E.unsafeToEncoding "\"monday\""
toEncodingDayOfWeek Tuesday   = E.unsafeToEncoding "\"tuesday\""
toEncodingDayOfWeek Wednesday = E.unsafeToEncoding "\"wednesday\""
toEncodingDayOfWeek Thursday  = E.unsafeToEncoding "\"thursday\""
toEncodingDayOfWeek Friday    = E.unsafeToEncoding "\"friday\""
toEncodingDayOfWeek Saturday  = E.unsafeToEncoding "\"saturday\""
toEncodingDayOfWeek Sunday    = E.unsafeToEncoding "\"sunday\""

instance ToFREDKey DayOfWeek where
    toFREDKey = toFREDKeyTextEnc toEncodingDayOfWeek

instance ToFRED QuarterOfYear where
    toFRED Q1 = "q1"
    toFRED Q2 = "q2"
    toFRED Q3 = "q3"
    toFRED Q4 = "q4"

    toEncoding = toEncodingQuarterOfYear

toEncodingQuarterOfYear :: QuarterOfYear -> E.Encoding' a
toEncodingQuarterOfYear Q1 = E.unsafeToEncoding "\"q1\""
toEncodingQuarterOfYear Q2 = E.unsafeToEncoding "\"q2\""
toEncodingQuarterOfYear Q3 = E.unsafeToEncoding "\"q3\""
toEncodingQuarterOfYear Q4 = E.unsafeToEncoding "\"q4\""

instance ToFREDKey QuarterOfYear where
    toFREDKey = toFREDKeyTextEnc toEncodingQuarterOfYear

-------------------------------------------------------------------------------
-- base Down
-------------------------------------------------------------------------------

deriving via Identity instance ToFRED1 Down

deriving via (a :: Type) instance ToFRED a => ToFRED (Down a)

-------------------------------------------------------------------------------
-- base Monoid/Semigroup
-------------------------------------------------------------------------------

deriving via Identity instance ToFRED1 Monoid.Dual
deriving via (a :: Type) instance ToFRED a => ToFRED (Monoid.Dual a)

deriving via Maybe instance ToFRED1 Monoid.First
deriving via Maybe a instance ToFRED a => ToFRED (Monoid.First a)

deriving via Maybe instance ToFRED1 Monoid.Last
deriving via Maybe a instance ToFRED a => ToFRED (Monoid.Last a)

deriving via Identity instance ToFRED1 Semigroup.Min
deriving via (a :: Type) instance ToFRED a => ToFRED (Semigroup.Min a)

deriving via Identity instance ToFRED1 Semigroup.Max
deriving via (a :: Type) instance ToFRED a => ToFRED (Semigroup.Max a)

deriving via Identity instance ToFRED1 Semigroup.First
deriving via (a :: Type) instance ToFRED a => ToFRED (Semigroup.First a)

deriving via Identity instance ToFRED1 Semigroup.Last
deriving via (a :: Type) instance ToFRED a => ToFRED (Semigroup.Last a)

deriving via Identity instance ToFRED1 Semigroup.WrappedMonoid
deriving via (a :: Type) instance ToFRED a => ToFRED (Semigroup.WrappedMonoid a)

deriving via Identity instance ToFRED1 Semigroup.Sum
deriving via (a :: Type) instance ToFRED a => ToFRED (Semigroup.Sum a)

deriving via Identity instance ToFRED1 Semigroup.Product
deriving via (a :: Type) instance ToFRED a => ToFRED (Semigroup.Product a)

deriving via Bool instance ToFRED Semigroup.All

deriving via Bool instance ToFRED Semigroup.Any


-------------------------------------------------------------------------------
-- data-fix
-------------------------------------------------------------------------------

instance ToFRED1 f => ToFRED (F.Fix f) where
    toFRED     = go where go (F.Fix f) = liftToFRED omitField go toFREDList f
    toEncoding = go where go (F.Fix f) = liftToEncoding omitField go toEncodingList f
    omitField  = go where go (F.Fix f) = liftOmitField go f

instance (ToFRED1 f, Functor f) => ToFRED (F.Mu f) where
    toFRED     = F.foldMu (liftToFRED (const False) id (listValue id))
    toEncoding = F.foldMu (liftToEncoding (const False) id (listEncoding id))

instance (ToFRED1 f, Functor f) => ToFRED (F.Nu f) where
    toFRED     = F.foldNu (liftToFRED (const False) id (listValue id))
    toEncoding = F.foldNu (liftToEncoding (const False) id (listEncoding id))

-------------------------------------------------------------------------------
-- network-uri
-------------------------------------------------------------------------------

instance ToFRED URI.URI where
    toFRED uri = toFRED (URI.uriToString id uri "")
    toEncoding = encodeURI

instance ToFREDKey URI.URI where
    toFREDKey = toFREDKeyTextEnc encodeURI

encodeURI :: URI.URI -> Encoding' a
encodeURI uri = E.string (URI.uriToString id uri "")

-------------------------------------------------------------------------------
-- strict
-------------------------------------------------------------------------------

instance (ToFRED a, ToFRED b) => ToFRED (S.These a b) where
    toFRED = toFRED . S.toLazy
    toEncoding = toEncoding . S.toLazy

instance ToFRED2 S.These where
    liftToFRED2 oa toa toas ob tob tobs = liftToFRED2 oa toa toas ob tob tobs . S.toLazy
    liftToEncoding2 oa toa toas ob tob tobs = liftToEncoding2 oa toa toas ob tob tobs . S.toLazy

instance ToFRED a => ToFRED1 (S.These a) where
    liftToFRED oa toa tos = liftToFRED oa toa tos . S.toLazy
    liftToEncoding oa toa tos = liftToEncoding oa toa tos . S.toLazy

instance (ToFRED a, ToFRED b) => ToFRED (S.Pair a b) where
    toFRED = toFRED . S.toLazy
    toEncoding = toEncoding . S.toLazy

instance ToFRED2 S.Pair where
    liftToFRED2 oa toa toas ob tob tobs = liftToFRED2 oa toa toas ob tob tobs . S.toLazy
    liftToEncoding2 oa toa toas ob tob tobs = liftToEncoding2 oa toa toas ob tob tobs . S.toLazy

instance ToFRED a => ToFRED1 (S.Pair a) where
    liftToFRED oa toa tos = liftToFRED oa toa tos . S.toLazy
    liftToEncoding oa toa tos = liftToEncoding oa toa tos . S.toLazy

instance (ToFRED a, ToFRED b) => ToFRED (S.Either a b) where
    toFRED = toFRED . S.toLazy
    toEncoding = toEncoding . S.toLazy

instance ToFRED2 S.Either where
    liftToFRED2 oa toa toas ob tob tobs = liftToFRED2 oa toa toas ob tob tobs . S.toLazy
    liftToEncoding2 oa toa toas ob tob tobs = liftToEncoding2 oa toa toas ob tob tobs . S.toLazy

instance ToFRED a => ToFRED1 (S.Either a) where
    liftToFRED oa toa tos = liftToFRED oa toa tos . S.toLazy
    liftToEncoding oa toa tos = liftToEncoding oa toa tos . S.toLazy

instance ToFRED a => ToFRED (S.Maybe a) where
    toFRED = toFRED . S.toLazy
    toEncoding = toEncoding . S.toLazy
    omitField = omitField . S.toLazy

instance ToFRED1 S.Maybe where
    liftToFRED oa toa tos = liftToFRED oa toa tos . S.toLazy
    liftToEncoding oa toa tos = liftToEncoding oa toa tos . S.toLazy
    liftOmitField oa = liftOmitField oa . S.toLazy

-------------------------------------------------------------------------------
-- tagged
-------------------------------------------------------------------------------

instance ToFRED1 Proxy where
    liftToFRED _ _ _ _ = Null
    liftToEncoding _ _ _ _ = E.null_
    liftOmitField _ _ = True

instance ToFRED (Proxy a) where
    toFRED _ = Null
    toEncoding _ = E.null_
    omitField _ = True

instance ToFRED2 Tagged where
    liftToFRED2 _ _ _ _ t _ (Tagged x) = t x
    liftToEncoding2 _ _ _ _ t _ (Tagged x) = t x
    liftOmitField2 _ = coerce

instance ToFRED1 (Tagged a) where
    liftToFRED _ t _ (Tagged x) = t x
    liftToEncoding _ t _ (Tagged x) = t x
    liftOmitField = coerce

instance ToFRED b => ToFRED (Tagged a b) where
    toFRED = toFRED1
    toEncoding = toEncoding1
    omitField = coerce (omitField @b)

instance ToFREDKey b => ToFREDKey (Tagged a b) where
    toFREDKey = contramapToFREDKeyFunction unTagged toFREDKey
    toFREDKeyList = contramapToFREDKeyFunction (fmap unTagged) toFREDKeyList

-------------------------------------------------------------------------------
-- these
-------------------------------------------------------------------------------

instance (ToFRED a, ToFRED b) => ToFRED (These a b) where
    toFRED (This a)    = object [ "This" .= a ]
    toFRED (That b)    = object [ "That" .= b ]
    toFRED (These a b) = object [ "This" .= a, "That" .= b ]

    toEncoding (This a)    = E.pairs $ "This" .= a
    toEncoding (That b)    = E.pairs $ "That" .= b
    toEncoding (These a b) = E.pairs $ "This" .= a <> "That" .= b

instance ToFRED2 These where
    liftToFRED2 _  toa _ _ _tob _ (This a)    = object [ "This" .= toa a ]
    liftToFRED2 _ _toa _ _  tob _ (That b)    = object [ "That" .= tob b ]
    liftToFRED2 _  toa _ _  tob _ (These a b) = object [ "This" .= toa a, "That" .= tob b ]

    liftToEncoding2 _  toa _ _ _tob _ (This a)    = E.pairs $ E.pair "This" (toa a)
    liftToEncoding2 _ _toa _ _  tob _ (That b)    = E.pairs $ E.pair "That" (tob b)
    liftToEncoding2 _  toa _ _  tob _ (These a b) = E.pairs $ E.pair "This" (toa a) <> E.pair "That" (tob b)

instance ToFRED a => ToFRED1 (These a) where
    liftToFRED _ _tob _ (This a)    = object [ "This" .= a ]
    liftToFRED _  tob _ (That b)    = object [ "That" .= tob b ]
    liftToFRED _  tob _ (These a b) = object [ "This" .= a, "That" .= tob b ]

    liftToEncoding _ _tob _ (This a)    = E.pairs $ "This" .= a
    liftToEncoding _  tob _ (That b)    = E.pairs $ E.pair "That" (tob b)
    liftToEncoding _  tob _ (These a b) = E.pairs $ "This" .= a <> E.pair "That" (tob b)

instance (ToFRED1 f, ToFRED1 g) => ToFRED1 (These1 f g) where
    liftToFRED o tx tl (This1 a)    = object [ "This" .= liftToFRED o tx tl a ]
    liftToFRED o tx tl (That1 b)    = object [ "That" .= liftToFRED o tx tl b ]
    liftToFRED o tx tl (These1 a b) = object [ "This" .= liftToFRED o tx tl a, "That" .= liftToFRED o tx tl b ]

    liftToEncoding o tx tl (This1 a)    = E.pairs $ E.pair "This" (liftToEncoding o tx tl a)
    liftToEncoding o tx tl (That1 b)    = E.pairs $ E.pair "That" (liftToEncoding o tx tl b)
    liftToEncoding o tx tl (These1 a b) = E.pairs $
        pair "This" (liftToEncoding o tx tl a) `mappend`
        pair "That" (liftToEncoding o tx tl b)

instance (ToFRED1 f, ToFRED1 g, ToFRED a) => ToFRED (These1 f g a) where
    toFRED     = toFRED1
    toEncoding = toEncoding1

-------------------------------------------------------------------------------
-- Instances for converting t map keys
-------------------------------------------------------------------------------

instance (ToFRED a, ToFRED b) => ToFREDKey (a,b)
instance (ToFRED a, ToFRED b, ToFRED c) => ToFREDKey (a,b,c)
instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d) => ToFREDKey (a,b,c,d)

instance ToFREDKey Char where
    toFREDKey = toFREDKeyText T.singleton
    toFREDKeyList = toFREDKeyText T.pack

instance (ToFREDKey a, ToFRED a) => ToFREDKey [a] where
    toFREDKey = toFREDKeyList

-------------------------------------------------------------------------------
-- Tuple instances
-------------------------------------------------------------------------------

instance ToFRED2 (,) where
    liftToFRED2 _ toA _ _ toB _ (a, b) = Array $ V.create $ do
        mv <- VM.unsafeNew 2
        VM.unsafeWrite mv 0 (toA a)
        VM.unsafeWrite mv 1 (toB b)
        return mv

    liftToEncoding2 _ toA _ _ toB _ (a, b) = E.list id [toA a, toB b]

instance (ToFRED a) => ToFRED1 ((,) a) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b) => ToFRED (a, b) where
    toFRED = toFRED2
    toEncoding = toEncoding2
    -- omitField = omitField2

instance (ToFRED a) => ToFRED2 ((,,) a) where
    liftToFRED2 _ toB _ _ toC _ (a, b, c) = Array $ V.create $ do
        mv <- VM.unsafeNew 3
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toB b)
        VM.unsafeWrite mv 2 (toC c)
        return mv

    liftToEncoding2 _ toB _ _ toC _ (a, b, c) = E.list id
      [ toEncoding a
      , toB b
      , toC c
      ]

instance (ToFRED a, ToFRED b) => ToFRED1 ((,,) a b) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c) => ToFRED (a, b, c) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b) => ToFRED2 ((,,,) a b) where
    liftToFRED2 _ toC _ _ toD _ (a, b, c, d) = Array $ V.create $ do
        mv <- VM.unsafeNew 4
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toC c)
        VM.unsafeWrite mv 3 (toD d)
        return mv

    liftToEncoding2 _ toC _ _ toD _ (a, b, c, d) = E.list id
      [ toEncoding a
      , toEncoding b
      , toC c
      , toD d
      ]

instance (ToFRED a, ToFRED b, ToFRED c) => ToFRED1 ((,,,) a b c) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d) => ToFRED (a, b, c, d) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c) => ToFRED2 ((,,,,) a b c) where
    liftToFRED2 _ toD _ _ toE _ (a, b, c, d, e) = Array $ V.create $ do
        mv <- VM.unsafeNew 5
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toD d)
        VM.unsafeWrite mv 4 (toE e)
        return mv

    liftToEncoding2 _ toD _ _ toE _ (a, b, c, d, e) = E.list id
      [ toEncoding a
      , toEncoding b
      , toEncoding c
      , toD d
      , toE e
      ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d) => ToFRED1 ((,,,,) a b c d) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e) => ToFRED (a, b, c, d, e) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d) => ToFRED2 ((,,,,,) a b c d) where
    liftToFRED2 _ toE _ _ toF _ (a, b, c, d, e, f) = Array $ V.create $ do
        mv <- VM.unsafeNew 6
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toE e)
        VM.unsafeWrite mv 5 (toF f)
        return mv

    liftToEncoding2 _ toE _ _ toF _ (a, b, c, d, e, f) = E.list id
      [ toEncoding a
      , toEncoding b
      , toEncoding c
      , toEncoding d
      , toE e
      , toF f
      ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e) => ToFRED1 ((,,,,,) a b c d e) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f) => ToFRED (a, b, c, d, e, f) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e) => ToFRED2 ((,,,,,,) a b c d e) where
    liftToFRED2 _ toF _ _ toG _ (a, b, c, d, e, f, g) = Array $ V.create $ do
        mv <- VM.unsafeNew 7
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toF f)
        VM.unsafeWrite mv 6 (toG g)
        return mv

    liftToEncoding2 _ toF _ _ toG _ (a, b, c, d, e, f, g) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toF f
        , toG g
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f) => ToFRED1 ((,,,,,,) a b c d e f) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g) => ToFRED (a, b, c, d, e, f, g) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f) => ToFRED2 ((,,,,,,,) a b c d e f) where
    liftToFRED2 _ toG _ _ toH _ (a, b, c, d, e, f, g, h) = Array $ V.create $ do
        mv <- VM.unsafeNew 8
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toG g)
        VM.unsafeWrite mv 7 (toH h)
        return mv

    liftToEncoding2 _ toG _ _ toH _ (a, b, c, d, e, f, g, h) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toG g
        , toH h
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g) => ToFRED1 ((,,,,,,,) a b c d e f g) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h) => ToFRED (a, b, c, d, e, f, g, h) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g) => ToFRED2 ((,,,,,,,,) a b c d e f g) where
    liftToFRED2 _ toH _ _ toI _ (a, b, c, d, e, f, g, h, i) = Array $ V.create $ do
        mv <- VM.unsafeNew 9
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toFRED g)
        VM.unsafeWrite mv 7 (toH h)
        VM.unsafeWrite mv 8 (toI i)
        return mv

    liftToEncoding2 _ toH _ _ toI _ (a, b, c, d, e, f, g, h, i) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toEncoding g
        , toH h
        , toI i
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h) => ToFRED1 ((,,,,,,,,) a b c d e f g h) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i) => ToFRED (a, b, c, d, e, f, g, h, i) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h) => ToFRED2 ((,,,,,,,,,) a b c d e f g h) where
    liftToFRED2 _ toI _ _ toJ _ (a, b, c, d, e, f, g, h, i, j) = Array $ V.create $ do
        mv <- VM.unsafeNew 10
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toFRED g)
        VM.unsafeWrite mv 7 (toFRED h)
        VM.unsafeWrite mv 8 (toI i)
        VM.unsafeWrite mv 9 (toJ j)
        return mv

    liftToEncoding2 _ toI _ _ toJ _ (a, b, c, d, e, f, g, h, i, j) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toEncoding g
        , toEncoding h
        , toI i
        , toJ j
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i) => ToFRED1 ((,,,,,,,,,) a b c d e f g h i) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j) => ToFRED (a, b, c, d, e, f, g, h, i, j) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i) => ToFRED2 ((,,,,,,,,,,) a b c d e f g h i) where
    liftToFRED2 _ toJ _ _ toK _ (a, b, c, d, e, f, g, h, i, j, k) = Array $ V.create $ do
        mv <- VM.unsafeNew 11
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toFRED g)
        VM.unsafeWrite mv 7 (toFRED h)
        VM.unsafeWrite mv 8 (toFRED i)
        VM.unsafeWrite mv 9 (toJ j)
        VM.unsafeWrite mv 10 (toK k)
        return mv

    liftToEncoding2 _ toJ _ _ toK _ (a, b, c, d, e, f, g, h, i, j, k) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toEncoding g
        , toEncoding h
        , toEncoding i
        , toJ j
        , toK k
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j) => ToFRED1 ((,,,,,,,,,,) a b c d e f g h i j) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k) => ToFRED (a, b, c, d, e, f, g, h, i, j, k) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j) => ToFRED2 ((,,,,,,,,,,,) a b c d e f g h i j) where
    liftToFRED2 _ toK _ _ toL _ (a, b, c, d, e, f, g, h, i, j, k, l) = Array $ V.create $ do
        mv <- VM.unsafeNew 12
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toFRED g)
        VM.unsafeWrite mv 7 (toFRED h)
        VM.unsafeWrite mv 8 (toFRED i)
        VM.unsafeWrite mv 9 (toFRED j)
        VM.unsafeWrite mv 10 (toK k)
        VM.unsafeWrite mv 11 (toL l)
        return mv

    liftToEncoding2 _ toK _ _ toL _ (a, b, c, d, e, f, g, h, i, j, k, l) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toEncoding g
        , toEncoding h
        , toEncoding i
        , toEncoding j
        , toK k
        , toL l
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k) => ToFRED1 ((,,,,,,,,,,,) a b c d e f g h i j k) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l) => ToFRED (a, b, c, d, e, f, g, h, i, j, k, l) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k) => ToFRED2 ((,,,,,,,,,,,,) a b c d e f g h i j k) where
    liftToFRED2 _ toL _ _ toM _ (a, b, c, d, e, f, g, h, i, j, k, l, m) = Array $ V.create $ do
        mv <- VM.unsafeNew 13
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toFRED g)
        VM.unsafeWrite mv 7 (toFRED h)
        VM.unsafeWrite mv 8 (toFRED i)
        VM.unsafeWrite mv 9 (toFRED j)
        VM.unsafeWrite mv 10 (toFRED k)
        VM.unsafeWrite mv 11 (toL l)
        VM.unsafeWrite mv 12 (toM m)
        return mv

    liftToEncoding2 _ toL _ _ toM _ (a, b, c, d, e, f, g, h, i, j, k, l, m) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toEncoding g
        , toEncoding h
        , toEncoding i
        , toEncoding j
        , toEncoding k
        , toL l
        , toM m
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l) => ToFRED1 ((,,,,,,,,,,,,) a b c d e f g h i j k l) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l, ToFRED m) => ToFRED (a, b, c, d, e, f, g, h, i, j, k, l, m) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l) => ToFRED2 ((,,,,,,,,,,,,,) a b c d e f g h i j k l) where
    liftToFRED2 _ toM _ _ toN _ (a, b, c, d, e, f, g, h, i, j, k, l, m, n) = Array $ V.create $ do
        mv <- VM.unsafeNew 14
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toFRED g)
        VM.unsafeWrite mv 7 (toFRED h)
        VM.unsafeWrite mv 8 (toFRED i)
        VM.unsafeWrite mv 9 (toFRED j)
        VM.unsafeWrite mv 10 (toFRED k)
        VM.unsafeWrite mv 11 (toFRED l)
        VM.unsafeWrite mv 12 (toM m)
        VM.unsafeWrite mv 13 (toN n)
        return mv

    liftToEncoding2 _ toM _ _ toN _ (a, b, c, d, e, f, g, h, i, j, k, l, m, n) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toEncoding g
        , toEncoding h
        , toEncoding i
        , toEncoding j
        , toEncoding k
        , toEncoding l
        , toM m
        , toN n
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l, ToFRED m) => ToFRED1 ((,,,,,,,,,,,,,) a b c d e f g h i j k l m) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l, ToFRED m, ToFRED n) => ToFRED (a, b, c, d, e, f, g, h, i, j, k, l, m, n) where
    toFRED = toFRED2
    toEncoding = toEncoding2

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l, ToFRED m) => ToFRED2 ((,,,,,,,,,,,,,,) a b c d e f g h i j k l m) where
    liftToFRED2 _ toN _ _ toO _ (a, b, c, d, e, f, g, h, i, j, k, l, m, n, o) = Array $ V.create $ do
        mv <- VM.unsafeNew 15
        VM.unsafeWrite mv 0 (toFRED a)
        VM.unsafeWrite mv 1 (toFRED b)
        VM.unsafeWrite mv 2 (toFRED c)
        VM.unsafeWrite mv 3 (toFRED d)
        VM.unsafeWrite mv 4 (toFRED e)
        VM.unsafeWrite mv 5 (toFRED f)
        VM.unsafeWrite mv 6 (toFRED g)
        VM.unsafeWrite mv 7 (toFRED h)
        VM.unsafeWrite mv 8 (toFRED i)
        VM.unsafeWrite mv 9 (toFRED j)
        VM.unsafeWrite mv 10 (toFRED k)
        VM.unsafeWrite mv 11 (toFRED l)
        VM.unsafeWrite mv 12 (toFRED m)
        VM.unsafeWrite mv 13 (toN n)
        VM.unsafeWrite mv 14 (toO o)
        return mv

    liftToEncoding2 _ toN _ _ toO _ (a, b, c, d, e, f, g, h, i, j, k, l, m, n, o) = E.list id
        [ toEncoding a
        , toEncoding b
        , toEncoding c
        , toEncoding d
        , toEncoding e
        , toEncoding f
        , toEncoding g
        , toEncoding h
        , toEncoding i
        , toEncoding j
        , toEncoding k
        , toEncoding l
        , toEncoding m
        , toN n
        , toO o
        ]

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l, ToFRED m, ToFRED n) => ToFRED1 ((,,,,,,,,,,,,,,) a b c d e f g h i j k l m n) where
    liftToFRED = liftToFRED2 omitField toFRED toFREDList
    liftToEncoding = liftToEncoding2 omitField toEncoding toEncodingList

instance (ToFRED a, ToFRED b, ToFRED c, ToFRED d, ToFRED e, ToFRED f, ToFRED g, ToFRED h, ToFRED i, ToFRED j, ToFRED k, ToFRED l, ToFRED m, ToFRED n, ToFRED o) => ToFRED (a, b, c, d, e, f, g, h, i, j, k, l, m, n, o) where
    toFRED = toFRED2
    toEncoding = toEncoding2

--------------------------------------------------------------------------------

-- | Wrap a list of pairs as an object.
class Monoid pairs => FromPairs enc pairs | enc -> pairs where
  fromPairs :: pairs -> enc

instance (a ~ Value) => FromPairs (Encoding' a) Series where
  fromPairs = E.pairs
  {-# INLINE fromPairs #-}

instance FromPairs Value (DList Pair) where
  fromPairs = object . toList
  {-# INLINE fromPairs #-}

-- | Like 'KeyValue' but the value is already converted to FRED
-- ('Value' or 'Encoding'), and the result actually represents lists of pairs
-- so it can be readily concatenated.
class Monoid kv => KeyValuePair v kv where
    pair :: Key -> v -> kv

instance (v ~ Value) => KeyValuePair v (DList Pair) where
    pair k v = DList.singleton (k .= v)
    {-# INLINE pair #-}

instance (e ~ Encoding) => KeyValuePair e Series where
    pair = E.pair
    {-# INLINE pair #-}
