-- | Parser from strict 'ByteString' to 'Tokens'.
module Data.Fred.Decoding.ByteString (
    bsToTokens,
) where

import           Data.ByteString          (ByteString)

import           Data.Fred.Decoding.Lexer
import           Data.Fred.Decoding.Tokens

-- | Lex (and parse) strict 'ByteString' into 'Tokens' stream.
--
-- The stream ends with the input that follows the value, which 'bsSpace' of
-- "Data.Fred.Decoding.Conversion" checks.
bsToTokens :: ByteString -> Tokens ByteString String
bsToTokens = strictTokens
