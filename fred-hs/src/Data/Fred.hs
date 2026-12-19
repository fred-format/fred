{-# LANGUAGE ScopedTypeVariables #-}
-- |
-- Module:      Data.Fred
-- Copyright:   (c) 2011-2016 Bryan O'Sullivan
--              (c) 2011 MailRank, Inc.
-- License:     BSD3
-- Stability:   experimental
-- Portability: portable
--
-- Types and functions for working efficiently with FRED data.
--
-- FRED (Flexible REpresentation of Data) is a superset of JSON with comments,
-- bare keys, tags, dates, bytes and raw strings. This library is a fork of
-- @aeson@ and keeps its API: 'FromFRED' and 'ToFRED' are the classes
-- @FromJSON@ and @ToJSON@ of @aeson@, and the other functions follow the same
-- pattern. Both packages can be used in the same program.

module Data.Fred
    (
    -- * How to use this library
    -- $use

    -- ** Writing instances by hand
    -- $manual

    -- ** Working with the AST
    -- $ast

    -- ** Decoding to a Haskell value
    -- $haskell

    -- ** Decoding a mixed-type object
    -- $mixed

    -- * Encoding and decoding
    -- $encoding_and_decoding

    -- ** Direct encoding
    -- $encoding

    -- * Remarks on specific encodings
    -- ** Tags and sum types
    -- $tags

    -- ** Time
    -- $time

    -- ** Bytes
    -- $bytes

    -- ** Numbers
    -- $numbers

    -- * Main encoding and decoding functions
      decode
    , decode'
    , eitherDecode
    , eitherDecode'
    , encode
    , encodeFile
    , encodeWith
    , EncodeOptions
    , bareKeys
    , defaultEncodeOptions
    -- ** Variants for strict bytestrings
    , decodeStrict
    , decodeFileStrict
    , decodeStrict'
    , decodeFileStrict'
    , eitherDecodeStrict
    , eitherDecodeFileStrict
    , eitherDecodeStrict'
    , eitherDecodeFileStrict'
    -- ** Variants for strict text
    , decodeStrictText
    , eitherDecodeStrictText
    -- ** Exception throwing variants
    , FredException (..)
    , throwDecode
    , throwDecodeStrict
    , throwDecodeStrictText
    , throwDecode'
    , throwDecodeStrict'
    -- * Core FRED types
    , Value(..)
    , NonFinite(..)
    , Temporal(..)
    , isTagName
    , Encoding
    , fromEncoding
    , Array
    , Object
    , Key
    -- * Convenience types
    , DotNetTime(..)
    -- * Type conversion
    , FromFRED(..)
    , Result(..)
    , fromFRED
    , ToFRED(..)
    , KeyValue(..)
    , KeyValueOmit(..)
    , (<?>)
    , JSONPath
    -- ** Keys for maps
    , ToFREDKey(..)
    , ToFREDKeyFunction(..)
    , FromFREDKey(..)
    , FromFREDKeyFunction(..)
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
    -- ** Generic FRED classes and options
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
    -- ** Generic and TH encoding configuration
    , Options
    , defaultOptions
    -- *** Options fields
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
    -- *** Options utilities
    , SumEncoding(..)
    , camelTo2
    , defaultTaggedObject
    -- ** Options for object keys
    , FREDKeyOptions
    , keyModifier
    , defaultFREDKeyOptions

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
    -- * Constructors and accessors
    , Series
    , pairs
    , foldable
    , (.:)
    , (.:?)
    , (.:!)
    , (.!=)
    , (.:?=)
    , (.:!=)
    , object
    -- * Parsing
    , parseIndexedFRED
    ) where

import Control.Monad.Catch (MonadThrow (..))
import Data.Fred.Types.FromFRED (parseIndexedFRED)
import Data.Fred.Encoding (encodingToLazyByteString)
import Data.Fred.Encoding.BareKeys (EncodeOptions, bareKeys, bareKeysBuilder, defaultEncodeOptions)
import Data.Fred.Types
import qualified Data.ByteString as B
import qualified Data.ByteString.Builder as BB
import qualified Data.ByteString.Lazy as L
import Data.Fred.Decoding (decode, eitherDecode, throwDecode, decodeStrict, eitherDecodeStrict, throwDecodeStrict)
import Data.Fred.Decoding (decodeStrictText, eitherDecodeStrictText, throwDecodeStrictText)

-- $setup
-- >>> :set -XOverloadedStrings

-- | Efficiently serialize a FRED value as a lazy 'L.ByteString'.
--
-- This is implemented in terms of the 'ToFRED' class's 'toEncoding' method.
encode :: (ToFRED a) => a -> L.ByteString
encode = encodingToLazyByteString . toEncoding

-- | Like 'encode' with options for the form of the document.
--
-- >>> encodeWith defaultEncodeOptions { bareKeys = True } (object ["a" .= True, "b c" .= False])
-- "{a:true,\"b c\":false}"
--
-- With 'bareKeys' the document is built in memory before it is returned.
encodeWith :: (ToFRED a) => EncodeOptions -> a -> L.ByteString
encodeWith opts
    | bareKeys opts = BB.toLazyByteString . bareKeysBuilder . L.toStrict . encode
    | otherwise     = encode

-- | Efficiently serialize a FRED value as a lazy 'L.ByteString' and write it to a file.
encodeFile :: (ToFRED a) => FilePath -> a -> IO ()
encodeFile fp = L.writeFile fp . encode

-- | Efficiently deserialize a FRED value from a file.
-- If this fails due to incomplete or invalid input, 'Nothing' is
-- returned.
--
-- The file must hold a single FRED document, in UTF-8.
--
-- Throws an exception when the file cannot be accessed
-- (e.g., it is missing or permissions are invalid).
-- This function uses 'Data.ByteString.readFile' without handling
-- any of its exceptions.
decodeFileStrict :: (FromFRED a) => FilePath -> IO (Maybe a)
decodeFileStrict = fmap decodeStrict . B.readFile

-- | Efficiently deserialize a FRED value from a lazy 'L.ByteString'.
-- If this fails due to incomplete or invalid input, 'Nothing' is
-- returned.
--
-- An alias for 'decode'.
--
decode' :: (FromFRED a) => L.ByteString -> Maybe a
decode' = decode
{-# INLINE decode' #-}

-- | Efficiently deserialize a FRED value from a strict 'B.ByteString'.
-- If this fails due to incomplete or invalid input, 'Nothing' is
-- returned.
--
-- An alias for 'decodeStrict'.
--
decodeStrict' :: (FromFRED a) => B.ByteString -> Maybe a
decodeStrict' = decodeStrict
{-# INLINE decodeStrict' #-}

-- | Efficiently deserialize a FRED value from a file.
-- If this fails due to incomplete or invalid input, 'Nothing' is
-- returned.
--
-- Throws an exception when the file cannot be accessed
-- (e.g., it is missing or permissions are invalid).
-- This function uses 'Data.ByteString.readFile' without handling
-- any of its exceptions.
--
-- An alias for 'decodeFileStrict'.
decodeFileStrict' :: (FromFRED a) => FilePath -> IO (Maybe a)
decodeFileStrict' = decodeFileStrict

-- | Like 'decodeFileStrict' but returns an error message when decoding fails.
--
-- Throws an exception when the file cannot be accessed
-- (e.g., it is missing or permissions are invalid).
-- This function uses 'Data.ByteString.readFile' without handling
-- any of its exceptions.
eitherDecodeFileStrict :: (FromFRED a) => FilePath -> IO (Either String a)
eitherDecodeFileStrict =
  fmap eitherDecodeStrict . B.readFile
{-# INLINE eitherDecodeFileStrict #-}

-- | Like 'decode'' but returns an error message when decoding fails.
--
-- An alias for 'eitherDecode'.
eitherDecode' :: (FromFRED a) => L.ByteString -> Either String a
eitherDecode' = eitherDecode
{-# INLINE eitherDecode' #-}

-- | Like 'decodeStrict'' but returns an error message when decoding fails.
--
-- An alias for 'eitherDecodeStrict'.
eitherDecodeStrict' :: (FromFRED a) => B.ByteString -> Either String a
eitherDecodeStrict' = eitherDecodeStrict
{-# INLINE eitherDecodeStrict' #-}

-- | Like 'decodeFileStrict'' but returns an error message when decoding fails.
--
-- Throws an exception when the file cannot be accessed
-- (e.g., it is missing or permissions are invalid).
-- This function uses 'Data.ByteString.readFile' without handling
-- any of its exceptions.
--
-- An alias for 'eitherDecodeFileStrict'.
eitherDecodeFileStrict' :: (FromFRED a) => FilePath -> IO (Either String a)
eitherDecodeFileStrict' = eitherDecodeFileStrict
{-# INLINE eitherDecodeFileStrict' #-}

-- | Like 'decode'' but throws a 'FredException' when decoding fails.
--
-- An alias for 'throwDecode'.
--
throwDecode' :: forall a m. (FromFRED a, MonadThrow m) => L.ByteString -> m a
throwDecode' = throwDecode
{-# INLINE throwDecode' #-}

-- | Like 'decodeStrict'' but throws a 'FredException' when decoding fails.
--
-- An alias for 'throwDecodeStrict'.
--
throwDecodeStrict' :: forall a m. (FromFRED a, MonadThrow m) => B.ByteString -> m a
throwDecodeStrict' = throwDecodeStrict
{-# INLINE throwDecodeStrict' #-}

-- $use
--
-- This section contains basic information on the different ways to
-- work with data using this library. These range from simple but
-- inflexible, to complex but flexible.
--
-- The most common way to use the library is to define a data type,
-- corresponding to some FRED data you want to work with, and then
-- write either a 'FromFRED' instance, a 'ToFRED' instance, or both
-- for that type.
--
-- For example, given this FRED data:
--
-- > { "name": "Joe", "age": 12 }
--
-- we create a matching data type:
--
-- > {-# LANGUAGE DeriveGeneric #-}
-- >
-- > import GHC.Generics
-- >
-- > data Person = Person {
-- >       name :: Text
-- >     , age  :: Int
-- >     } deriving (Generic, Show)
--
-- The @LANGUAGE@ pragma and 'Generic' instance let us write empty
-- 'FromFRED' and 'ToFRED' instances for which the compiler will
-- generate sensible default implementations.
--
-- @
-- instance 'ToFRED' Person where
--     \-- No need to provide a 'toFRED' implementation.
--
--     \-- For efficiency, we write a simple 'toEncoding' implementation, as
--     \-- the default version uses 'toFRED'.
--     'toEncoding' = 'genericToEncoding' 'defaultOptions'
--
-- instance 'FromFRED' Person
--     \-- No need to provide a 'parseFRED' implementation.
-- @
--
-- We can now encode a value like so:
--
-- > >>> encode (Person {name = "Joe", age = 12})
-- > "{\"name\":\"Joe\",\"age\":12}"

-- $manual
--
-- When necessary, we can write 'ToFRED' and 'FromFRED' instances by
-- hand.  This is valuable when the FRED-on-the-wire and Haskell data
-- are different or otherwise need some more carefully managed
-- translation.  Let's revisit our FRED data:
--
-- > { "name": "Joe", "age": 12 }
--
-- We once again create a matching data type, without bothering to add
-- a 'Generic' instance this time:
--
-- > data Person = Person {
-- >       name :: Text
-- >     , age  :: Int
-- >     } deriving Show
--
-- To decode data, we need to define a 'FromFRED' instance:
--
-- > {-# LANGUAGE OverloadedStrings #-}
-- >
-- > instance FromFRED Person where
-- >     parseFRED = withObject "Person" $ \v -> Person
-- >         <$> v .: "name"
-- >         <*> v .: "age"
--
-- We can now parse the FRED data like so:
--
-- > >>> decode "{\"name\":\"Joe\",\"age\":12}" :: Maybe Person
-- > Just (Person {name = "Joe", age = 12})
--
-- To encode data, we need to define a 'ToFRED' instance. Let's begin
-- with an instance written entirely by hand.
--
-- @
-- instance ToFRED Person where
--     \-- this generates a 'Value'
--     'toFRED' (Person name age) =
--         'object' [\"name\" '.=' name, \"age\" '.=' age]
--
--     \-- this encodes directly to a bytestring Builder
--     'toEncoding' (Person name age) =
--         'pairs' (\"name\" '.=' name '<>' \"age\" '.=' age)
-- @
--
-- We can now encode a value like so:
--
-- > >>> encode (Person {name = "Joe", age = 12})
-- > "{\"name\":\"Joe\",\"age\":12}"
--
-- There are predefined 'FromFRED' and 'ToFRED' instances for many
-- types. Here's an example using lists and 'Int's:
--
-- > >>> decode "[1,2,3]" :: Maybe [Int]
-- > Just [1,2,3]
--
-- And here's an example using the 'Data.Map.Map' type to get a map of
-- 'Int's.
--
-- > >>> decode "{\"foo\":1,\"bar\":2}" :: Maybe (Map String Int)
-- > Just (fromList [("bar",2),("foo",1)])

-- While the notes below focus on decoding, you can apply almost the
-- same techniques to /encoding/ data. (The main difference is that
-- encoding always succeeds, but decoding has to handle the
-- possibility of failure, where an input doesn't match our
-- expectations.)
--
-- See the documentation of 'FromFRED' and 'ToFRED' for some examples
-- of how you can automatically derive instances in many common
-- circumstances.

-- $ast
--
-- Sometimes you want to work with JSON data directly, without first
-- converting it to a custom data type. This can be useful if you want
-- to e.g. convert FRED data to YAML data, without knowing what the
-- contents of the original FRED data was. The 'Value' type, which is
-- an instance of 'FromFRED', is used to represent an arbitrary FRED
-- AST (abstract syntax tree). Example usage:
--
-- > >>> decode "{\"foo\": 123}" :: Maybe Value
-- > Just (Object (fromList [("foo",Number 123)]))
--
-- > >>> decode "{\"foo\": [\"abc\",\"def\"]}" :: Maybe Value
-- > Just (Object (fromList [("foo",Array (fromList [String "abc",String "def"]))]))
--
-- Once you have a 'Value' you can write functions to traverse it and
-- make arbitrary transformations.

-- $haskell
--
-- We can decode to any instance of 'FromFRED':
--
-- > λ> decode "[1,2,3]" :: Maybe [Int]
-- > Just [1,2,3]
--
-- Alternatively, there are instances for standard data types, so you
-- can use them directly. For example, use the 'Data.Map.Map' type to
-- get a map of 'Int's.
--
-- > λ> import Data.Map
-- > λ> decode "{\"foo\":1,\"bar\":2}" :: Maybe (Map String Int)
-- > Just (fromList [("bar",2),("foo",1)])

-- $mixed
--
-- The above approach with maps of course will not work for mixed-type
-- objects that don't follow a strict schema, but there are a couple
-- of approaches available for these.
--
-- The 'Object' type contains FRED objects:
--
-- > λ> decode "{\"name\":\"Dave\",\"age\":2}" :: Maybe Object
-- > Just (fromList [("name",String "Dave"),("age",Number 2)])
--
-- You can extract values from it with a parser using 'parse',
-- 'parseEither' or, in this example, 'parseMaybe':
--
-- > λ> do result <- decode "{\"name\":\"Dave\",\"age\":2}"
-- >       flip parseMaybe result $ \obj -> do
-- >         age <- obj .: "age"
-- >         name <- obj .: "name"
-- >         return (name ++ ": " ++ show (age*2))
-- >
-- > Just "Dave: 4"
--
-- Considering that any type that implements 'FromFRED' can be used
-- here, this is quite a powerful way to parse FRED. See the
-- documentation in 'FromFRED' for how to implement this class for
-- your own data types.
--
-- The downside is that you have to write the parser yourself; the
-- upside is that you have complete control over the way the FRED is
-- parsed.

-- $encoding_and_decoding
--
-- Decoding is a two-step process: the bytes are converted to a 'Value', then
-- the 'FromFRED' class is used to convert to the desired type.
--
-- There are two ways to encode a value.
--
-- * Convert to a 'Value' using 'toFRED', then encode that.
--
-- * Directly encode (to what will become a 'L.ByteString') using
--   'toEncoding', which is faster and takes less memory.
--
-- For convenience, the 'encode' and 'decode' functions combine both
-- steps.

-- $encoding
--
-- A \"direct\" encoder converts straight from a source Haskell value
-- to a 'L.ByteString' without constructing an intermediate 'Value'.
-- The default implementation of 'toEncoding' uses 'toFRED', so an instance
-- must define 'toEncoding' to get that speed.
--
-- To write a minimal implementation of direct encoding, your type
-- must implement GHC's 'Generic' class, and your code should look
-- like this:
--
-- @
--     'toEncoding' = 'genericToEncoding' 'defaultOptions'
-- @
--
-- What if you have more elaborate encoding needs?  For example,
-- perhaps you need to change the names of object keys, omit parts of
-- a value.
--
-- To encode to a FRED \"object\", use the 'pairs' function.
--
-- @
--     'toEncoding' (Person name age) =
--         'pairs' (\"name\" '.=' name '<>' \"age\" '.=' age)
-- @
--
-- Any container type that implements 'Foldable' can be encoded to a
-- FRED \"array\" using 'foldable'.
--
-- > > import Data.Sequence as Seq
-- > > encode (Seq.fromList [1,2,3])
-- > "[1,2,3]"

-- $tags
--
-- A value of FRED can have a tag: a name, with optional metadata, before the
-- value.
--
-- > Circle (unit = "cm") {radius: 1}
--
-- In a 'Value' it is a 'Tag', with the name, the metadata and the value. A name
-- alone is written with a dot, as in @.Point@, and has the value 'Null'.
--
-- Any other type ignores the tags: @Meters 3@ decodes to the 'Int' 3. An
-- instance that needs the tag reads it with 'withTag'. The functions 'withObject',
-- 'withText' and so on ignore the tags as well; an instance that matches the
-- constructors of 'Value' itself must call 'untag' first.
--
-- The instances derived for sum types write each constructor as a tag, and read
-- it back:
--
-- > data Shape = Circle { radius :: Double } | Square Double | Point
-- >     deriving Generic
-- >
-- > Circle {"radius":1.5}
-- > Square 2.5
-- > .Point
--
-- These documents are not JSON. For the encoding of @aeson@, set 'sumEncoding'
-- to 'defaultTaggedObject'. A type where no constructor has fields is written as
-- strings (see 'allNullaryToStringTag'), and is read from strings and from tags.
--
-- A 'Maybe' reads 'Null' as 'Nothing', even with a tag, unless the type inside
-- it accepts the tagged null. So a nullary constructor with a wrong name, as in
-- @.Piont@, is 'Nothing' for @Maybe Shape@ and an error for @Shape@.

-- $time
--
-- FRED has literals for dates and times, and the types of the
-- <https://hackage.haskell.org/package/time time> library use them:
--
-- > Day          2026-12-18
-- > TimeOfDay    12:30:00
-- > LocalTime    2026-12-18T12:30:00
-- > ZonedTime    2026-12-18T12:30:00-03:00
-- > UTCTime      2026-12-18T15:30:00Z
--
-- Each type is read from its own literal only, except that 'Data.Time.UTCTime'
-- takes a date-time with any offset. A date-time without an offset is not a
-- 'Data.Time.UTCTime', and no part of a value is dropped to make it fit. A
-- fraction of a second has at most 12 digits, the precision of
-- 'Data.Fixed.Pico'; a document with more is an error.
--
-- For documents in plain JSON, the types are also read from strings in the
-- formats that @aeson@ accepts, such as @\"2026-12-18T15:30:00Z\"@. Values with
-- no literal in FRED (a year before 0 or after 9999) are written as such
-- strings. The other types of the library, such as
-- 'Data.Time.Calendar.Month.Month' and 'Data.Time.DiffTime', are encoded as in
-- @aeson@, and the keys of an object are always text.

-- $bytes
--
-- A strict, lazy or short 'B.ByteString' is written as the bytes of FRED,
-- @#\"aGk=\"@, and is read from them only. A string is an error, since the
-- encoding of its text is unknown.

-- $numbers
--
-- @inf@, @-inf@ and @nan@ are numbers in FRED. The type @Scientific@ cannot hold
-- them, so in a 'Value' they are 'NonFinite', and the other numbers are
-- 'Number'. For 'Double' and 'Float' there is no difference. They are also read
-- from the forms that @aeson@ writes: the strings @\"+inf\"@ and @\"-inf\"@, and
-- @null@ for NaN.
--
-- As in @aeson@, a 'Number' does not keep the form of the number: @1.0@ and @1@
-- are the same 'Value', and @-0.0@ is 0.

-- $optionsFields
-- The functions here are in fact record fields of the 'Options' type.
