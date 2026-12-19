-- |
-- Module:      Data.Fred.Text
-- Copyright:   (c) 2012-2016 Bryan O'Sullivan
--              (c) 2011 MailRank, Inc.
-- License:     BSD3
-- Stability:   experimental
-- Portability: portable
--
-- Most frequently, you'll probably want to encode straight to UTF-8
-- (the standard FRED encoding) using 'Data.Fred.encode'.
--
-- You can use the conversions to 'Builder's when embedding FRED messages as
-- parts of a protocol.

module Data.Fred.Text
    (
      encodeToLazyText
    , encodeToTextBuilder
    ) where

import Data.Fred.Types (ToFRED(..))
import Data.Fred.Encoding (encodingToLazyByteString)
import Data.Text.Lazy.Builder (Builder)
import qualified Data.Text.Lazy.Builder as TB
import qualified Data.Text.Lazy as LT
import qualified Data.Text.Lazy.Encoding as LT

-- | Encode a FRED 'Value' to a "Data.Text.Lazy"
--
-- /Note:/ uses 'toEncoding'
encodeToLazyText :: ToFRED a => a -> LT.Text
encodeToLazyText = LT.decodeUtf8 . encodingToLazyByteString . toEncoding

-- | Encode a FRED 'Value' to a "Data.Text" 'Builder', which can be
-- embedded efficiently in a text-based protocol.
--
-- If you are going to immediately encode straight to a
-- 'Data.ByteString.Lazy.ByteString', it is more efficient to use 'Data.Fred.encode' (lazy ByteString)
-- or @'Data.Fred.fromEncoding' . 'toEncoding'@ ('Builder') instead.
encodeToTextBuilder :: ToFRED a => a -> Builder
encodeToTextBuilder = TB.fromLazyText . encodeToLazyText
