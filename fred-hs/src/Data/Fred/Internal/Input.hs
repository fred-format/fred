{-# LANGUAGE BangPatterns #-}
-- | What the lexer needs from its input, so that one lexer reads both strict
-- and lazy bytes. The lexer is specialised to each of them, so nothing here
-- is called through a dictionary.
module Data.Fred.Internal.Input (
    Input (..),
    isSpace,
) where

import           Data.ByteString               (ByteString)
import           Data.Word                     (Word8)

import qualified Data.ByteString               as BS
import qualified Data.ByteString.Lazy          as LBS
import qualified Data.ByteString.Lazy.Internal as LBS (ByteString (..))
import qualified Data.ByteString.Unsafe        as BS (unsafeDrop, unsafeTake)

-- | The white space of FRED.
isSpace :: Word8 -> Bool
isSpace w = w == 0x20 || w == 0x0a || w == 0x0d || w == 0x09
{-# INLINE isSpace #-}

class Input i where
    uncons :: i -> Maybe (Word8, i)
    -- | Skip white space.
    skipSpace :: i -> i
    -- | The first bytes. There must be that many.
    unsafeTake :: Int -> i -> ByteString
    -- | Drop bytes. There must be that many.
    unsafeDrop :: Int -> i -> i
    -- | The first bytes, or less if there are not that many.
    take :: Int -> i -> ByteString
    -- | Drop a prefix, given with its length.
    stripPrefix :: ByteString -> Int -> i -> Maybe i
    span :: (Word8 -> Bool) -> i -> (ByteString, i)
    elemIndex :: Word8 -> i -> Maybe Int

instance Input BS.ByteString where
    uncons = BS.uncons
    {-# INLINE uncons #-}
    skipSpace = BS.dropWhile isSpace
    {-# INLINE skipSpace #-}
    unsafeTake = BS.unsafeTake
    {-# INLINE unsafeTake #-}
    unsafeDrop = BS.unsafeDrop
    {-# INLINE unsafeDrop #-}
    take = BS.take
    {-# INLINE take #-}
    stripPrefix prefix n input
        | BS.isPrefixOf prefix input = Just (BS.unsafeDrop n input)
        | otherwise                  = Nothing
    {-# INLINE stripPrefix #-}
    span = BS.span
    {-# INLINE span #-}
    elemIndex = BS.elemIndex
    {-# INLINE elemIndex #-}

instance Input LBS.ByteString where
    uncons = LBS.uncons
    {-# INLINE uncons #-}
    skipSpace = LBS.dropWhile isSpace
    {-# INLINE skipSpace #-}
    unsafeTake = Data.Fred.Internal.Input.take
    {-# INLINE unsafeTake #-}

    unsafeDrop 0 input = input
    unsafeDrop n (LBS.Chunk c cs)
        | n < BS.length c = LBS.Chunk (BS.unsafeDrop n c) cs
        | otherwise       = unsafeDrop (n - BS.length c) cs
    unsafeDrop _ LBS.Empty = LBS.Empty

    take n (LBS.Chunk c _) | n <= BS.length c = BS.unsafeTake n c
    take n input = LBS.toStrict (LBS.take (fromIntegral n) input)

    stripPrefix prefix n input
        | Data.Fred.Internal.Input.take n input == prefix = Just (unsafeDrop n input)
        | otherwise                                       = Nothing
    {-# INLINE stripPrefix #-}

    span p input = case LBS.span p input of
        (prefix, rest) -> (LBS.toStrict prefix, rest)
    elemIndex w = fmap fromIntegral . LBS.elemIndex w
