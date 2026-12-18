-- | Parser from lazy 'ByteString' to 'Tokens'.
module Data.Fred.Decoding.ByteString.Lazy (
    lbsToTokens,
) where

import           Data.ByteString.Lazy     (ByteString)

import           Data.Fred.Decoding.Lexer
import           Data.Fred.Decoding.Tokens

-- | Lex (and parse) lazy 'ByteString' into 'Tokens' stream.
--
-- The stream ends with the input that follows the value, which 'lbsSpace' of
-- "Data.Fred.Decoding.Conversion" checks.
lbsToTokens :: ByteString -> Tokens ByteString String
lbsToTokens = lazyTokens
