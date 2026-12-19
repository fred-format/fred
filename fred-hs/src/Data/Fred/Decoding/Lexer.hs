{-# LANGUAGE BangPatterns        #-}
{-# LANGUAGE OverloadedStrings   #-}
{-# LANGUAGE ScopedTypeVariables #-}
{-# LANGUAGE ViewPatterns        #-}
{-# OPTIONS_GHC -O2 #-}
-- | The lexer and parser from bytes to 'Tokens'.
--
-- It keeps the structure that @aeson@ has for JSON, so a JSON document runs
-- the same code as there. What FRED adds is in the last cases of each
-- function, which a JSON document does not reach.
module Data.Fred.Decoding.Lexer (
    strictTokens,
    lazyTokens,
    isBlank,
) where

import           Data.ByteString              (ByteString)
import           Data.Char                    (chr)
import           Data.Integer.Conversion      (byteStringToInteger)
import           Data.Text                    (Text)
import           Data.Word                    (Word8)
import           Prelude                      hiding (span, take)

import qualified Data.ByteString              as BS
import qualified Data.ByteString.Lazy         as LBS
import qualified Data.Scientific              as Sci
import qualified Data.Word8.Patterns          as W8

import           Data.Fred.Decoding.Internal
import           Data.Fred.Decoding.Literals
import           Data.Fred.Decoding.Tokens
import           Data.Fred.Internal.Input
import           Data.Fred.Internal.Syntax    (isKeyword, isNameByte, isNameStart)
import           Data.Fred.Internal.Text      (unsafeDecodeASCII)
import           Data.Fred.Internal.Unescape  (unescapeText)
import           Data.Fred.Types.Scalar

import qualified Data.Fred.Key                as Key

strictTokens :: BS.ByteString -> Tokens BS.ByteString String
strictTokens = tokens

lazyTokens :: LBS.ByteString -> Tokens LBS.ByteString String
lazyTokens = tokens

type Parser i tk k = i -> (i -> k) -> tk k String

-- | How an array or a record continues after its closing bracket.
type End i tk k = i -> tk k String

tokens :: forall i. Input i => i -> Tokens i String
tokens = goStart where
    -- The whole document. An array or an object at this level takes appends.
    goStart :: i -> Tokens i String
    goStart (skipSpace -> bs) = case uncons bs of
        Just (W8.LEFT_CURLY, !bs1)  -> TkRecordOpen (goR bs1 appendR)
        Just (W8.LEFT_SQUARE, !bs1) -> TkArrayOpen (goA bs1 appendA)
        Just (W8.SLASH, !bs1)       -> comment goStart tkErr bs1
        _                           -> goT bs id

    appendA :: End i TkArray i
    appendA bs = case append bs of
        Nothing  -> TkArrayEnd bs
        Just bs1 -> TkItem $ goT bs1 appendA

    appendR :: End i TkRecord i
    appendR bs = case append bs of
        Nothing  -> TkRecordEnd bs
        Just bs1 -> goKey bs1 appendR

    append :: i -> Maybe i
    append (skipSpace -> bs) = case uncons bs of
        Just (W8.ASTERISK, bs1) -> Just bs1
        Just (W8.SLASH, bs1)    -> comment append (const Nothing) bs1
        _                       -> Nothing

    goT :: Parser i Tokens k
    goT (skipSpace -> bs) k = case uncons bs of
        Nothing         -> tkErr "Unexpected end-of-input, expecting FRED value"
        Just (!w, !bs1) -> tokenCase w bs1 bs k

    tokenCase
        :: Word8              -- head
        -> i                  -- tail
        -> i                  -- whole input, needed for number parsing
        -> (i -> k)           -- continuation
        -> Tokens k String
    tokenCase W8.LEFT_CURLY   !bs !_   k      = TkRecordOpen (goR bs (TkRecordEnd . k))
    tokenCase W8.LEFT_SQUARE   bs  _   k      = TkArrayOpen (goA bs (TkArrayEnd . k))
    tokenCase W8.DOUBLE_QUOTE  bs  _   k      = scanStringLiteral (\t bs' -> TkText t (k bs')) tkErr bs
    tokenCase W8.HYPHEN        bs  _   k      = scanNumberLiteral (\n bs' -> TkNumber (negateNumber n) (k bs')) (goNumberWord True bs k) tkErr bs
    tokenCase w                _   wbs k
        | W8.DIGIT_0 <= w, w <= W8.DIGIT_9    = scanNumberLiteral (\n bs' -> TkNumber n (k bs')) (goNumberWord False wbs k) tkErr wbs
    tokenCase W8.LOWER_N       bs  _   k
        | Just bs1 <- stripPrefix "ull" 3 bs, ends bs1  = TkLit LitNull (k bs1)
    tokenCase W8.LOWER_T       bs  _   k
        | Just bs1 <- stripPrefix "rue" 3 bs, ends bs1  = TkLit LitTrue (k bs1)
    tokenCase W8.LOWER_F       bs  _   k
        | Just bs1 <- stripPrefix "alse" 4 bs, ends bs1 = TkLit LitFalse (k bs1)
    -- FRED
    tokenCase W8.SLASH         bs  _   k      = comment (`goT` k) tkErr bs
    tokenCase W8.GRAVE         bs  _   k      = scanRaw (\t bs' -> TkText t (k bs')) tkErr bs
    tokenCase W8.NUMBER        bs  wbs k      = case uncons bs of
        Just (W8.DOUBLE_QUOTE, bs1) -> scanBytes (\b bs' -> TkBytes b (k bs')) tkErr bs1
        _                           -> unexpected wbs "FRED value"
    tokenCase W8.PERIOD        bs  _   k      = scanName goNullary tkErr bs
      where goNullary name bs1
                | isKeyword name = tkErr $ "A keyword cannot be a tag: " ++ show name
                | otherwise      = TkTag name (goMeta bs1 (\bs2 -> TkLit LitNull (k bs2)))
    tokenCase w                _   wbs k
        | isNameStart w                       = scanName goWord tkErr wbs
      where goWord name bs1
                | not (isKeyword name) = TkTag name (goMeta bs1 (`goT` k))
                | not (ends bs1)       = unexpected bs1 "a separator"
                | otherwise            = case name of
                    "null"  -> TkLit LitNull (k bs1)
                    "true"  -> TkLit LitTrue (k bs1)
                    "false" -> TkLit LitFalse (k bs1)
                    "inf"   -> TkNumber (NumNonFinite PosInfinity) (k bs1)
                    _       -> TkNumber (NumNonFinite NaN) (k bs1)
    tokenCase _                _   wbs _      = unexpected wbs "FRED value"

    -- A word that starts like a number and is not one of FRED. The minus sign
    -- is not part of the input.
    goNumberWord :: Bool -> Parser i Tokens k
    goNumberWord negative bs k
        | not (ends bs1) = unexpected bs1 "a separator"
        | otherwise = case numberWord negative word of
            Left e                -> tkErr e
            Right (OtherNumber n) -> TkNumber n (k bs1)
            Right (Timed t)       -> TkTemporal t (k bs1)
            Right (Separated digits) ->
                scanNumberLiteral (\n _ -> TkNumber (if negative then negateNumber n else n) (k bs1))
                    (tkErr "Invalid number literal") tkErr digits
      where
        (word, bs1) = span isWordByte bs

    -- Metadata of a tag, if there is any
    goMeta :: forall k. Parser i TkRecord k
    goMeta (skipSpace -> bs0) k = case uncons bs0 of
        Just (W8.LEFT_PAREN, bs1) -> goM bs1
        Just (W8.SLASH, bs1)      -> comment (`goMeta` k) tkErr bs1
        _                         -> TkRecordEnd (k bs0)
      where
        goM, goM1 :: i -> TkRecord k String
        goM (skipSpace -> bs) = case uncons bs of
            Just (W8.RIGHT_PAREN, bs1) -> TkRecordEnd (k bs1)
            Just (W8.SLASH, bs1)       -> comment goM tkErr bs1
            _                          -> scanKey goM' tkErr bs
        goM1 (skipSpace -> bs) = case uncons bs of
            Just (W8.COMMA, bs1)       -> goM bs1
            Just (W8.SLASH, bs1)       -> comment goM1 tkErr bs1
            _                          -> goM bs
        goM' :: Text -> i -> TkRecord k String
        goM' t (skipSpace -> bs) = case uncons bs of
            Just (W8.EQUAL, bs1)       -> TkPair (Key.fromText t) $ goT bs1 goM1
            Just (W8.SLASH, bs1)       -> comment (goM' t) tkErr bs1
            _                          -> unexpected bs "="

    -- Array, at the start or after a comma
    goA :: i -> End i TkArray k -> TkArray k String
    goA (skipSpace -> bs) end = case uncons bs of
        Nothing                      -> tkErrEOF "FRED value or ]"
        Just (W8.RIGHT_SQUARE, !bs1) -> end bs1
        Just (W8.SLASH, !bs1)        -> comment (`goA` end) tkErr bs1
        Just (w,  !bs1)              -> TkItem $ tokenCase w bs1 bs $ \bs2 -> goA1 bs2 end

    -- after an item
    goA1 :: i -> End i TkArray k -> TkArray k String
    goA1 (skipSpace -> bs) end = case uncons bs of
        Nothing                      -> tkErrEOF "FRED value, comma or ]"
        Just (W8.RIGHT_SQUARE, !bs1) -> end bs1
        Just (W8.COMMA, !bs1)        -> goA bs1 end
        Just (W8.SLASH, !bs1)        -> comment (`goA1` end) tkErr bs1
        Just (w,  !bs1)              -> TkItem $ tokenCase w bs1 bs $ \bs2 -> goA1 bs2 end

    -- Record, at the start or after a comma
    goR :: i -> End i TkRecord k -> TkRecord k String
    goR (skipSpace -> bs) end = case uncons bs of
        Nothing                       -> tkErrEOF "record key or }"
        Just (W8.DOUBLE_QUOTE,  !bs1) -> goRK bs1 end         -- "
        Just (W8.RIGHT_CURLY, !bs1)   -> end bs1              -- }
        Just (W8.SLASH, !bs1)         -> comment (`goR` end) tkErr bs1
        Just _                        -> scanKey (\t bs1 -> goRK' t bs1 end) tkErr bs

    -- after record pair
    goR1 :: i -> End i TkRecord k -> TkRecord k String
    goR1 (skipSpace -> bs) end = case uncons bs of
        Nothing                       -> tkErrEOF "record key, comma or }"
        Just (W8.COMMA, !bs1)         -> goR bs1 end
        Just (W8.RIGHT_CURLY, !bs1)   -> end bs1
        Just (W8.SLASH, !bs1)         -> comment (`goR1` end) tkErr bs1
        Just _                        -> scanKey (\t bs1 -> goRK' t bs1 end) tkErr bs

    -- key of record (after double quote)
    goRK :: i -> End i TkRecord k -> TkRecord k String
    goRK bs1 end = scanStringLiteral (\t bs -> goRK' t bs end) tkErr bs1

    -- after key of a record, expecting :
    goRK' :: Text -> i -> End i TkRecord k -> TkRecord k String
    goRK' t (skipSpace -> bs) end = case uncons bs of
        Just (W8.COLON, !bs3) -> TkPair (Key.fromText t) $ goT bs3 $ \bs4 -> goR1 bs4 end
        Just (W8.SLASH, !bs3) -> comment (\bs4 -> goRK' t bs4 end) tkErr bs3
        _                     -> unexpected bs ":"

    -- A key, and the rest of its pair, without a closing bracket: what
    -- follows the asterisk of an append.
    goKey :: i -> End i TkRecord k -> TkRecord k String
    goKey (skipSpace -> bs) end = case uncons bs of
        Just (W8.SLASH, bs1) -> comment (`goKey` end) tkErr bs1
        _                    -> scanKey (\t bs1 -> goValue t bs1) tkErr bs
      where
        goValue t (skipSpace -> bs1) = case uncons bs1 of
            Just (W8.COLON, bs2) -> TkPair (Key.fromText t) $ goT bs2 end
            Just (W8.SLASH, bs2) -> comment (goValue t) tkErr bs2
            _                    -> unexpected bs1 ":"
{-# SPECIALISE tokens :: BS.ByteString -> Tokens BS.ByteString String #-}
{-# SPECIALISE tokens :: LBS.ByteString -> Tokens LBS.ByteString String #-}

unexpected :: (Input i, AsError t) => i -> String -> t k String
unexpected bs expected = tkErr $ case uncons bs of
    Nothing -> "Unexpected end-of-input, expecting " ++ expected
    Just _  -> "Unexpected " ++ show (take 30 bs) ++ ", expecting " ++ expected

tkErrEOF :: AsError t => String ->  t k String
tkErrEOF expected = tkErr $
    "Unexpected end-of-input, expecting " ++ expected
{-# INLINE tkErrEOF #-}

-------------------------------------------------------------------------------
-- Delimiters and comments
-------------------------------------------------------------------------------

-- | Whether a scalar can end before this byte. Numbers do not use it for the
-- colon, which may be the one of a time.
isDelimiter :: Word8 -> Bool
isDelimiter w = w == W8.COMMA || isSpace w || w == W8.RIGHT_CURLY || w == W8.RIGHT_SQUARE || case w of
    W8.LEFT_CURLY  -> True
    W8.LEFT_SQUARE -> True
    W8.COLON       -> True
    W8.SLASH       -> True
    W8.LEFT_PAREN  -> True
    W8.RIGHT_PAREN -> True
    W8.EQUAL       -> True
    W8.ASTERISK    -> True
    _              -> False
{-# INLINE isDelimiter #-}

-- | Whether a scalar can end before this input.
ends :: Input i => i -> Bool
ends bs = maybe True (isDelimiter . fst) (uncons bs)
{-# INLINE ends #-}

-- | Bytes of a number, a date or a time.
isWordByte :: Word8 -> Bool
isWordByte w = isNameByte w && w < 0x80 || w == W8.COLON

-- | Skip a comment, given what follows its first slash.
comment :: Input i => (i -> r) -> (String -> r) -> i -> r
comment ok err bs0 = case uncons bs0 of
    Just (W8.SLASH, bs)
        | BS.isValidUtf8 text -> ok rest
        | otherwise           -> err "Invalid UTF-8 in a comment"
      where (text, rest) = span (/= W8.LF) bs
    _ -> err "Unexpected \"/\", a comment starts with two"

-- | Whether the input has only white space and comments.
isBlank :: Input i => i -> Bool
isBlank (skipSpace -> bs) = case uncons bs of
    Nothing              -> True
    Just (W8.SLASH, bs1) -> comment isBlank (const False) bs1
    Just _               -> False
{-# SPECIALISE isBlank :: BS.ByteString -> Bool #-}
{-# SPECIALISE isBlank :: LBS.ByteString -> Bool #-}

-------------------------------------------------------------------------------
-- Names, raw strings and bytes
-------------------------------------------------------------------------------

scanName :: Input i => (Text -> i -> r) -> (String -> r) -> i -> r
scanName ok err bs = case uncons bs of
    Just (w, _) | isNameStart w -> either err (`ok` rest) (identifier name)
      where (name, rest) = span isNameByte bs
    _ -> err ("Unexpected " ++ show (take 30 bs) ++ ", expecting a name")

-- | A key in any of its forms.
scanKey :: Input i => (Text -> i -> r) -> (String -> r) -> i -> r
scanKey ok err bs = case uncons bs of
    Just (W8.DOUBLE_QUOTE, bs1)  -> scanStringLiteral ok err bs1
    Just (W8.GRAVE, bs1)         -> scanRaw ok err bs1
    Just (w, _) | isNameStart w  -> scanName ok err bs
                | otherwise      -> err ("Unexpected " ++ show (take 30 bs) ++ ", expecting a key")
    Nothing                      -> err "Unexpected end-of-input, expecting a key"

-- | A raw string, after its first backtick. It ends at the first run of
-- backticks as long as the one that opens it.
scanRaw :: Input i => (Text -> i -> r) -> (String -> r) -> i -> r
scanRaw ok err bs0 = go 0 body where
    (fence, body) = span (== W8.GRAVE) bs0

    go !n bs = case elemIndex W8.GRAVE bs of
        Nothing -> err "Unexpected end-of-input while parsing raw string"
        Just i
            | BS.length run == BS.length fence -> either err (`ok` rest) (rawString (unsafeTake (n + i) body))
            | otherwise                        -> go (n + i + 1 + BS.length run) rest
          where (run, rest) = span (== W8.GRAVE) (unsafeDrop (i + 1) bs)

-- | Bytes, after the opening quote.
scanBytes :: Input i => (ByteString -> i -> r) -> (String -> r) -> i -> r
scanBytes ok err bs = case uncons rest of
    Just (_, bs1) -> either err (`ok` bs1) (bytes text)
    Nothing       -> err "Unexpected end-of-input while parsing bytes"
  where
    (text, rest) = span (/= W8.DOUBLE_QUOTE) bs

-------------------------------------------------------------------------------
-- Text
-------------------------------------------------------------------------------

scanStringLiteral
    :: forall i r. Input i
    => (Text -> i -> r)
    -> (String -> r)
    -> i
    -> r
scanStringLiteral ok err bs0 = go 0 bs0 where
    go :: Int -> i -> r
    go !n !bs = case uncons bs of
        Nothing          -> errEnd
        Just (34, _)     -> ok (unsafeDecodeASCII (unsafeTake n bs0)) (unsafeDrop (n + 1) bs0)
        Just (92, bs')   -> goSlash (n + 1) bs'
        Just (w8, bs')
            | w8 < 0x20  -> errCC
            | w8 >= 0x80 -> goEsc (n + 1) bs'
            | otherwise  -> go (n + 1) bs'

    -- in goEsc and goSlash we don't need to check for control characters as unescapeText verifies that.
    goEsc :: Int -> i -> r
    goEsc !n !bs = case uncons bs of
        Nothing        -> errEnd
        Just (34, _)   -> case unescapeText (unsafeTake n bs0) of
            Right t -> ok t (unsafeDrop (n + 1) bs0)
            Left e  -> err (show e)
        Just (92, bs') -> goSlash (n + 1) bs'
        Just (w8, bs')
            | w8 < 0x20  -> errCC
            | otherwise  -> goEsc (n + 1) bs'

    goSlash :: Int -> i -> r
    goSlash !n !bs = case uncons bs of
        Nothing       -> errEnd
        Just (_, bs') -> goEsc (n + 1) bs'

    errEnd = err "Unexpected end-of-input while parsing string literal"
    errCC  = err "Unexpected control character while parsing string literal"

-------------------------------------------------------------------------------
-- Number
-------------------------------------------------------------------------------

--
-- number   := integer fraction exponent
-- integer  := 0 | [1-9][0-9]* | -0 | -[1-9][0-9]*
-- fraction := "" | . [0-9]+
-- exponent := "" | E sign [0-9]+ | e sign [0-9]+
-- sign     := "" | - | +
--
-- This scanner doesn't recognize the leading minus sign, we recognize only integer := 0 | [1-9][0-9]*,
-- as the minus sign is recognized by outer scanner already.
--
scanNumberLiteral
    :: forall i r. Input i
    => (Number -> i -> r)
    -> r              -- what to do if it is not a number of FRED
    -> (String -> r)
    -> i
    -> r
scanNumberLiteral kont other err bs0 = state_start bs0 where
    state_start :: i -> r
    state_start !bs = case uncons bs of
        Nothing                      -> other
        Just (w8, bs')
            | W8.DIGIT_0 < w8, w8 <= W8.DIGIT_9 -> state_i1 1 bs'
            | W8.DIGIT_0 == w8                  -> state_after0 bs'
            | otherwise                         -> other

    state_after0 :: i -> r
    state_after0 !bs = case uncons bs of
        Nothing                         -> kont (NumInteger 0) bs
        Just (w8, bs')
            | W8.DIGIT_0 <= w8, w8 <= W8.DIGIT_9   -> other
            | W8.PERIOD == w8                      -> go_dec 0 bs'
            | W8.LOWER_E == w8 || W8.UPPER_E == w8 -> go_sci 0 0 bs'
            | endsNumber w8                        -> kont (NumInteger 0) bs
            | otherwise                            -> other

    state_i1 :: Int -> i -> r
    state_i1 !n !bs = case uncons bs of
        Nothing                         -> kont (NumInteger int) bs
        Just (w8, bs')
            | W8.DIGIT_0 <= w8, w8 <= W8.DIGIT_9   -> state_i1 (n + 1) bs'
            | W8.PERIOD == w8                      -> go_dec int bs'
            | W8.LOWER_E == w8 || W8.UPPER_E == w8 -> go_sci int 0 bs'
            | endsNumber w8                        -> kont (NumInteger int) bs
            | otherwise                            -> other
      where
        int = byteStringToInteger (unsafeTake n bs0)

    go_dec :: Integer -> i -> r
    go_dec !int !bs1 = case uncons bs1 of
        Nothing                       -> errEnd
        Just (w8, bs')
            | W8.DIGIT_0 <= w8, w8 <= W8.DIGIT_9 -> state_dec 1 bs'
            | otherwise                          -> err $ "Unexpected " ++ show w8 ++ " while parsing number literal"
      where
        state_dec :: Int -> i -> r
        state_dec !n !bs = case uncons bs of
            Nothing                         -> kont (NumDecimal dec) bs
            Just (w8, bs')
                | W8.DIGIT_0 <= w8, w8 <= W8.DIGIT_9    -> state_dec (n + 1) bs'
                | W8.LOWER_E == w8 || W8.UPPER_E == w8  -> go_sci coef (negate n) bs'
                | endsNumber w8                         -> kont (NumDecimal dec) bs
                | otherwise                             -> other
          where
            frac = byteStringToInteger (unsafeTake n bs1)
            coef = int * 10 ^ n + frac
            dec  = Sci.scientific coef (negate n)

    go_sci :: Integer -> Int -> i -> r
    go_sci !coef !exp10 !bs2 = case uncons bs2 of
        Nothing                       -> errEnd
        Just (w8, bs')
            | W8.DIGIT_0 <= w8, w8 <= W8.DIGIT_9 -> go_sci_pos coef exp10 bs2 1 bs'
            | W8.PLUS == w8                      -> case uncons bs' of
                Nothing                          -> errEnd
                Just (w8', bs'')
                    | W8.DIGIT_0 <= w8', w8' <= W8.DIGIT_9 -> go_sci_pos coef exp10 bs' 1 bs''
                    | otherwise                            -> errUnx w8'
            | W8.HYPHEN == w8         -> case uncons bs' of
                Nothing               -> errEnd
                Just (w8', bs'')
                    | W8.DIGIT_0 <= w8', w8' <= W8.DIGIT_9 -> go_sci_neg coef exp10 bs' 1 bs''
                    | otherwise                            -> errUnx w8'
            | otherwise                                    -> errUnx w8

    go_sci_pos, go_sci_neg :: Integer -> Int -> i -> Int -> i -> r
    go_sci_pos !coef !exp10 !bs2 !n !bs = case uncons bs of
        Just (w8, bs')
            | W8.DIGIT_0 <= w8, w8 <= W8.DIGIT_9 -> go_sci_pos coef exp10 bs2 (n + 1) bs'
            | not (endsNumber w8)                -> other
        -- Technically it would be more lenient to bound `toInteger exp10 + exp10'`
        -- but the extra complexity is not worth it.
        _ | exp10' <= toInteger (maxBound :: Int) -> kont (NumScientific sci) bs
        _ -> err "Scientific notation with exponent too large"
      where
        exp10' = byteStringToInteger (unsafeTake n bs2)
        sci = Sci.scientific coef (exp10 + fromInteger exp10')

    go_sci_neg !coef !exp10 !bs2 !n !bs = case uncons bs of
        Just (w8, bs')
            | W8.DIGIT_0 <= w8, w8 <= W8.DIGIT_9 -> go_sci_neg coef exp10 bs2 (n + 1) bs'
            | not (endsNumber w8)                -> other
        _ | exp10' <= - toInteger (minBound - exp10) -> kont (NumScientific sci) bs
        _ -> err "Scientific notation with exponent too small"
      where
        exp10' = byteStringToInteger (unsafeTake n bs2)
        sci = Sci.scientific coef (exp10 - fromInteger exp10')

    -- A colon may be part of a time.
    endsNumber w8 = isDelimiter w8 && w8 /= W8.COLON

    errEnd    = err "Unexpected end-of-input while parsing number literal"
    errUnx w8 = err $ "Unexpected " ++ show (chr (fromIntegral w8)) ++ " while parsing number literal"
