{-# LANGUAGE BangPatterns #-}
{-# LANGUAGE RankNTypes   #-}
module Data.Fred.Decoding.Conversion (
    bsSpace,
    lbsSpace,
    toEitherValue,
    toResultValue,
    Result (..),
) where

import           Data.Fred.Key             (Key)

import qualified Data.Fred.KeyMap          as KM
import qualified Data.Fred.Types.Internal  as A
import qualified Data.ByteString            as B
import qualified Data.ByteString.Lazy       as L
import qualified Data.Vector                as V

import           Data.Fred.Decoding.Lexer  (isBlank)
import           Data.Fred.Decoding.Tokens

-- | Whether the input has only white space and comments.
bsSpace :: B.ByteString -> Bool
bsSpace = isBlank

-- | Whether the input has only white space and comments.
lbsSpace :: L.ByteString -> Bool
lbsSpace = isBlank

-- | Convert 'Tokens' to 'A.Value'.
--
-- The resulting value will be in normal form if its forced.
-- In other words, there shouldn't be thunks inside.
--
toEitherValue
    :: Tokens k e             -- ^ tokens
    -> Either e (A.Value, k)  -- ^ either token error or value and leftover.
toEitherValue t = unResult (toResultValue t) Left $ \v k -> Right (v, k)

toResultValue
    :: Tokens k e           -- ^ tokens
    -> Result e k A.Value   -- ^ either token error or value and leftover.
toResultValue t0 = Result (convert t0)

convert :: Tokens k e -> (e -> r) -> (A.Value -> k -> r) -> r
convert (TkLit l k)        _ f = f (lit l) k where
    lit :: Lit -> A.Value
    lit LitNull  = A.Null
    lit LitTrue  = A.Bool True
    lit LitFalse = A.Bool False
convert (TkText t k)       _ f = f (A.String t) k
convert (TkNumber n k)     _ f = f (num n) k where
    num :: Number -> A.Value
    num (NumInteger m)    = A.Number (fromInteger m)
    num (NumDecimal s)    = A.Number s
    num (NumScientific s) = A.Number s
    num (NumNonFinite s)  = A.NonFinite s
convert (TkArrayOpen arr)  g f = convertA arr g $ \xs k -> f (A.Array xs) k
convert (TkRecordOpen rec) g f = convertR rec g $ \xs k -> f (A.Object xs) k
convert (TkErr e)          g _ = g e
convert (TkTemporal t k)   _ f = f (A.Temporal t) k
convert (TkBytes b k)      _ f = f (A.Bytes b) k
convert (TkTag t ts)       g f = convertR ts g $ \meta toks -> convert toks g $ \v k -> f (A.Tag t meta v) k

convertA :: TkArray k e -> (e -> r) -> (A.Array -> k -> r) -> r
convertA tka err kont = goA 0 id tka err $ \n xs -> kont (V.fromListN n xs) where
    goA :: Int                           -- size accumulator
        -> ([A.Value] -> [A.Value])      -- dlist accumulator
        -> TkArray k e                   -- array tokens
        -> (e -> r)                      -- error continuation
        -> (Int -> [A.Value] -> k -> r)  -- success continuation
        -> r
    goA !n !acc (TkItem toks)  g f = convert toks g $ \ !v k -> goA (succ n) (acc . (v :)) k g f
    goA !n !acc (TkArrayEnd k) _ f = f n (acc []) k
    goA !_ !_   (TkArrayErr e) g _ = g e

convertR :: TkRecord k e -> (e -> r) -> (A.Object -> k -> r) -> r
convertR tkr err kont = goR [] tkr err $ kont . KM.fromListWith (\_ old -> old) where
    -- we accumulate keys in reverse order: of two equal keys, the one that
    -- comes first in this list is the last one of the document, which wins.
    goR :: [(Key, A.Value)]
        -> TkRecord k e
        -> (e -> r)
        -> ([(Key, A.Value)] -> k -> r)
        -> r
    -- here we don't strictly need bang on !v as KM is a Strict (in values) map.
    -- but we force the value sooner.
    goR !acc (TkPair t toks) g f = convert toks g $ \ !v k -> goR ((t , v) : acc) k g f
    goR !acc (TkRecordEnd k) _ f = f acc k
    goR !_   (TkRecordErr e) g _ = g e

newtype Result e k a = Result
    { unResult :: forall r. (e -> r) -> (a -> k -> r) -> r }
