{-# LANGUAGE OverloadedStrings #-}
-- | Encoding with options.
module Data.Fred.Encoding.BareKeys (
    EncodeOptions (..),
    defaultEncodeOptions,
    bareKeysBuilder,
) where

import           Data.ByteString           (ByteString)
import           Data.ByteString.Builder   (Builder, byteString)

import qualified Data.ByteString           as B
import qualified Data.Word8.Patterns       as W8

import           Data.Fred.Decoding.Literals (identifier)
import           Data.Fred.Internal.Syntax (isNameByte, isNameStart)

-- | How to write a document. Use 'defaultEncodeOptions' and record syntax, so
-- that your code compiles when there are more options.
newtype EncodeOptions = EncodeOptions
    { bareKeys :: Bool
      -- ^ Write keys without quotes if they are identifiers.
    }
  deriving (Eq, Show)

-- | Keys have quotes, so a value with nothing that JSON lacks is written as
-- JSON.
defaultEncodeOptions :: EncodeOptions
defaultEncodeOptions = EncodeOptions { bareKeys = False }

-- | Remove the quotes of the keys that are identifiers from a document.
--
-- This works on the text, so it keeps the order of the keys and the form of
-- the numbers that the encoder of each type chose. Comments and raw strings
-- can only come from 'Data.Fred.Encoding.unsafeToEncoding'.
bareKeysBuilder :: ByteString -> Builder
bareKeysBuilder text = case B.uncons rest of
    Nothing -> byteString before
    Just (W8.DOUBLE_QUOTE, rest1)
        | isKey, bare content -> byteString before <> byteString content <> bareKeysBuilder after
        | otherwise           -> copy (stringEnd 0 rest1 + 2)
      where
        content = B.take (stringEnd 0 rest1) rest1
        after = B.drop (B.length content + 1) rest1
        isKey = case B.uncons after of
            Just (w, _) -> w == W8.COLON || w == W8.EQUAL
            Nothing     -> False
    Just (W8.GRAVE, _) -> copy (B.length fence + B.length body + B.length fence)
      where
        (fence, rest1) = B.span (== W8.GRAVE) rest
        (body, _) = B.breakSubstring fence rest1
    _ -> copy (B.length (B.takeWhile (/= W8.LF) rest))
  where
    (before, rest) = B.break (\w -> w == W8.DOUBLE_QUOTE || w == W8.GRAVE || w == W8.SLASH) text
    copy n = byteString (B.take (B.length before + n) text) <> bareKeysBuilder (B.drop (B.length before + n) text)

    bare content = case B.uncons content of
        Just (w, _) -> isNameStart w && B.all isNameByte content && either (const False) (const True) (identifier content)
        Nothing     -> False

-- | The position of the quote that ends a string.
stringEnd :: Int -> ByteString -> Int
stringEnd n text = case B.findIndex (\w -> w == W8.DOUBLE_QUOTE || w == W8.BACKSLASH) text of
    Just i | B.index text i == W8.BACKSLASH -> stringEnd (n + i + 2) (B.drop (i + 2) text)
           | otherwise                      -> n + i
    Nothing                                 -> n + B.length text
