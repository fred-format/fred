{-# LANGUAGE BangPatterns #-}
-- | The characters of identifiers: bare keys and tag names.
module Data.Fred.Internal.Syntax (
    isIdentifier,
    isTagName,
    isKeyword,
    isNameByte,
    isNameStart,
    validNonASCII,
) where

import           Data.Bits (unsafeShiftR, (.&.))
import           Data.Char (isAscii, ord)
import           Data.Text (Text)
import           Data.Word (Word64, Word8)

import qualified Data.Text as T

-- | Whether the text can be written as a key without quotes.
isIdentifier :: Text -> Bool
isIdentifier t = case T.uncons t of
    Nothing      -> False
    Just (c, cs) -> start c && T.all valid cs
  where
    start c = if isAscii c then isNameStart (fromIntegral (ord c)) else validNonASCII c
    valid c = if isAscii c then isNameByte (fromIntegral (ord c)) else validNonASCII c

-- | Whether the text can be the name of a tag: an identifier that is not one
-- of the keywords @true@, @false@, @null@, @inf@ and @nan@.
isTagName :: Text -> Bool
isTagName t = isIdentifier t && not (isKeyword t)

isKeyword :: Text -> Bool
isKeyword t = T.length t <= 5 && t `elem` map T.pack ["true", "false", "null", "inf", "nan"]

-- | Bytes that an identifier may contain. Every byte of a non-ASCII character
-- passes; 'validNonASCII' decides about those after decoding.
isNameByte :: Word8 -> Bool
isNameByte = member 0xd3ff687a00000000 0x57fffffec7ffffff
{-# INLINE isNameByte #-}

-- | Bytes that an identifier may start with.
isNameStart :: Word8 -> Bool
isNameStart = member 0 0x07fffffe87ffffff
{-# INLINE isNameStart #-}

-- | Membership in a set with the given ASCII bytes, as two bit masks, and
-- every other byte.
member :: Word64 -> Word64 -> Word8 -> Bool
member !low !high !w
    | w < 64    = bit low w
    | w < 128   = bit high (w - 64)
    | otherwise = True
  where
    bit mask i = (mask `unsafeShiftR` fromIntegral i) .&. 1 == 1
{-# INLINE member #-}

-- | Whether an identifier may contain this non-ASCII character: not a C1
-- control, not a space, not U+200B or U+FEFF.
validNonASCII :: Char -> Bool
validNonASCII c
    | c <= '\xa0' = False
    | otherwise   = not (c >= '\x2000' && c <= '\x200b' || c `elem` "\x1680\x2028\x2029\x202f\x205f\x3000\xfeff")
