{-# LANGUAGE BangPatterns #-}
-- | Base64 with the standard alphabet (RFC 4648, section 4).
module Data.Fred.Internal.Base64 (
    decodeBase64,
    encodeBase64,
) where

import           Data.Bits                (unsafeShiftL, unsafeShiftR, (.&.), (.|.))
import           Data.ByteString          (ByteString)
import           Data.ByteString.Builder  (Builder)
import           Data.Word                (Word32, Word8)

import qualified Data.ByteString          as B
import qualified Data.ByteString.Builder  as BB
import qualified Data.ByteString.Char8    as B8
import qualified Data.ByteString.Unsafe   as B (unsafeIndex)

-- | Decode text without whitespace. The padding is optional, but when present
-- it must be complete. The unused bits of the last character are ignored.
decodeBase64 :: ByteString -> Maybe ByteString
decodeBase64 text
    | padding > 2 || padding > 0 && B.length text `rem` 4 /= 0 = Nothing
    | n `rem` 4 == 1                                           = Nothing
    | B.any ((== invalid) . value) digits                      = Nothing
    | otherwise = Just (fst (B.unfoldrN (n * 3 `quot` 4) next 0))
  where
    digits = B8.dropWhileEnd (== '=') text
    n = B.length digits
    padding = B.length text - n

    value w = B.unsafeIndex values (fromIntegral w)
    digit i = if i < n then value (B.unsafeIndex digits i) else 0

    next :: Int -> Maybe (Word8, Int)
    next i = Just (byte, i + 1)
      where
        (group, position) = i `quotRem` 3
        !start = group * 4 + position
        !byte = case position of
            0 -> digit start `unsafeShiftL` 2 .|. digit (start + 1) `unsafeShiftR` 4
            1 -> digit start `unsafeShiftL` 4 .|. digit (start + 1) `unsafeShiftR` 2
            _ -> digit start `unsafeShiftL` 6 .|. digit (start + 1)

invalid :: Word8
invalid = 0xff

-- | The value of each byte as a digit, or 'invalid'.
values :: ByteString
values = B.pack [maybe invalid fromIntegral (B.elemIndex w alphabet) | w <- [0 .. 255]]
{-# NOINLINE values #-}

alphabet :: ByteString
alphabet = B8.pack "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
{-# NOINLINE alphabet #-}

-- | Encode with padding. The output is produced in chunks, so it does not
-- hold the whole text in memory.
encodeBase64 :: ByteString -> Builder
encodeBase64 input
    | B.null input = mempty
    | otherwise    = BB.byteString (encodeChunk (B.take size input)) <> encodeBase64 (B.drop size input)
  where
    size = 3 * 4096

encodeChunk :: ByteString -> ByteString
encodeChunk input = fst (B.unfoldrN ((n + 2) `quot` 3 * 4) next 0)
  where
    n = B.length input
    byte i = if i < n then fromIntegral (B.unsafeIndex input i) else 0 :: Word32

    next :: Int -> Maybe (Word8, Int)
    next i = Just (character, i + 1)
      where
        (group, position) = i `quotRem` 4
        !start = group * 3
        !bits = byte start `unsafeShiftL` 16 .|. byte (start + 1) `unsafeShiftL` 8 .|. byte (start + 2)
        !character
            | start + position > n = 0x3d
            | otherwise = B.unsafeIndex alphabet (fromIntegral (bits `unsafeShiftR` (18 - 6 * position) .&. 0x3f))
