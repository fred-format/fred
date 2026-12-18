{-# LANGUAGE BangPatterns      #-}
{-# LANGUAGE OverloadedStrings #-}
-- | The values of the literals that JSON does not have, given their text.
--
-- The lexer calls these functions only when a document uses such a literal.
-- All of them take linear time, except for the conversion of an integer, which
-- takes as long as a few multiplications of its size.
module Data.Fred.Decoding.Literals (
    NumberWord (..),
    numberWord,
    identifier,
    rawString,
    bytes,
    isDigit,
) where

import           Data.Bits                 (unsafeShiftL, (.|.))
import           Data.ByteString           (ByteString)
import           Data.Fixed                (Fixed (..), Pico)
import           Data.Integer.Conversion   (byteStringToInteger)
import           Data.List                 (intersperse)
import           Data.Text                 (Text)
import           Data.Time                 (Day, LocalTime (..), TimeOfDay (..), TimeZone, ZonedTime (..), fromGregorianValid, minutesToTimeZone, utc)
import           Data.Word                 (Word8)

import qualified Data.ByteString           as B
import qualified Data.ByteString.Char8     as B8
import qualified Data.ByteString.Unsafe    as B (unsafeIndex)
import qualified Data.Text                 as T
import qualified Data.Text.Encoding        as TE
import qualified Data.Word8.Patterns       as W8

import           Data.Fred.Decoding.Tokens (Number (..))
import           Data.Fred.Internal.Base64 (decodeBase64)
import           Data.Fred.Internal.Syntax (validNonASCII)
import           Data.Fred.Internal.Text   (unsafeDecodeASCII)
import           Data.Fred.Types.Scalar

-------------------------------------------------------------------------------
-- Numbers, dates and times
-------------------------------------------------------------------------------

-- | What a word that starts like a number, but is not a FRED number, denotes.
data NumberWord
    = Separated !ByteString  -- ^ digits with separators: the text without them
    | OtherNumber !Number
    | Timed !Temporal

numberWord
    :: Bool        -- ^ whether a minus sign comes before the word
    -> ByteString  -- ^ the word, without the sign
    -> Either String NumberWord
numberWord negative word
    | negative, word == "inf"                = Right (OtherNumber (NumNonFinite NegInfinity))
    | not negative, isTime || isDate         = Timed <$> temporal word
    | not negative, "0x" `B.isPrefixOf` word = radix 4
    | not negative, "0o" `B.isPrefixOf` word = radix 3
    | not negative, "0b" `B.isPrefixOf` word = radix 1
    | B.elem W8.UNDERSCORE word              = Separated <$> withoutSeparators isDigit word
    | leadingZero                            = Left "Number literal with leading zero"
    | otherwise                              = Left ("Invalid number literal " ++ show (B.take 30 word))
  where
    isTime = B8.elemIndex ':' word == Just 2
    isDate = B8.elemIndex '-' word == Just 4 && B.all isDigit (B.take 4 word)
    leadingZero = B.length word > 1 && "0" `B.isPrefixOf` word && isDigit (B.unsafeIndex word 1)
    radix bits = do
        digits <- withoutSeparators (isRadixDigit bits) (B.drop 2 word)
        if not (B.null digits) && B.all (isRadixDigit bits) digits
            then Right (OtherNumber (NumInteger (fromDigits bits digits)))
            else Left ("Invalid integer literal " ++ show (B.take 30 word))

isDigit :: Word8 -> Bool
isDigit w = W8.DIGIT_0 <= w && w <= W8.DIGIT_9
{-# INLINE isDigit #-}

isRadixDigit :: Int -> Word8 -> Bool
isRadixDigit 4 w = isDigit w || (W8.LOWER_A <= w && w <= W8.LOWER_F) || (W8.UPPER_A <= w && w <= W8.UPPER_F)
isRadixDigit 3 w = W8.DIGIT_0 <= w && w <= W8.DIGIT_7
isRadixDigit _ w = w == W8.DIGIT_0 || w == W8.DIGIT_1

-- | Remove the separators. Each one must be between two digits.
withoutSeparators :: (Word8 -> Bool) -> ByteString -> Either String ByteString
withoutSeparators digit word
    | all between (B.elemIndices W8.UNDERSCORE word) = Right (B.filter (/= W8.UNDERSCORE) word)
    | otherwise = Left "A digit separator must be between two digits"
  where
    between i = i > 0 && i + 1 < B.length word && digit (B.unsafeIndex word (i - 1)) && digit (B.unsafeIndex word (i + 1))

-- | The integer with these digits, of the given number of bits each. It
-- splits the digits in halves, since adding one digit at a time would take
-- quadratic time.
fromDigits :: Int -> ByteString -> Integer
fromDigits bits = go
  where
    go digits
        | n <= 16   = toInteger (B.foldl' (\acc w -> acc `unsafeShiftL` bits .|. digitValue w) (0 :: Word) digits)
        | otherwise = go high `unsafeShiftL` (bits * half) .|. go low
      where
        n = B.length digits
        half = n `quot` 2
        (high, low) = B.splitAt (n - half) digits

    digitValue w
        | w <= W8.DIGIT_9 = fromIntegral (w - W8.DIGIT_0)
        | w >= W8.LOWER_A = fromIntegral (w - W8.LOWER_A + 10)
        | otherwise       = fromIntegral (w - W8.UPPER_A + 10)

-- | A date, a time or a date-time, in the format of RFC 3339.
temporal :: ByteString -> Either String Temporal
temporal word
    | B8.elemIndex ':' word == Just 2 = do
        (time, end) <- timeOfDay word
        if B.null end then Right (Time time) else shape
    | B.length word == 10 = Date <$> day word
    | otherwise = do
        date <- day word
        case B8.uncons (B.drop 10 word) of
            Just (t, rest) | t == 'T' || t == 't' -> do
                (time, end) <- timeOfDay rest
                let local = LocalTime date time
                if B.null end
                    then Right (LocalDateTime local)
                    else OffsetDateTime . ZonedTime local <$> offset end
            _ -> shape
  where
    shape :: Either String a
    shape = Left ("Invalid date or time " ++ show (B.take 40 word))
    range = Left ("Date or time out of range " ++ show (B.take 40 word))

    day :: ByteString -> Either String Day
    day s
        | matches "0000-00-00" s = maybe range Right (fromGregorianValid (toInteger (int 0 4 s)) (int 5 2 s) (int 8 2 s))
        | otherwise              = shape

    timeOfDay :: ByteString -> Either String (TimeOfDay, ByteString)
    timeOfDay s
        | not (matches "00:00:00" s)              = shape
        | hour > 23 || minute > 59 || second > 60 = range
        | otherwise = case B8.uncons rest of
            Just ('.', fraction) -> do
                let (digits, end) = B.span isDigit fraction
                if B.null digits then shape else do
                    pico <- picoseconds digits
                    Right (TimeOfDay hour minute (fromIntegral second + pico), end)
            _ -> Right (TimeOfDay hour minute (fromIntegral second), rest)
      where
        hour = int 0 2 s
        minute = int 3 2 s
        second = int 6 2 s
        rest = B.drop 8 s

    -- The type of time zones keeps minutes, so -00:00 is read as Z.
    offset :: ByteString -> Either String TimeZone
    offset s
        | s == "Z" || s == "z"                         = Right utc
        | B.length s /= 6                              = shape
        | matches "+00:00" s                           = minutesToTimeZone <$> minutes
        | matches "-00:00" s                           = minutesToTimeZone . negate <$> minutes
        | otherwise                                    = shape
      where
        minutes
            | int 1 2 s > 23 || int 4 2 s > 59 = range
            | otherwise                        = Right (int 1 2 s * 60 + int 4 2 s)

    -- Whether the text starts like the pattern, where 0 stands for a digit.
    matches pat s = B.length s >= B.length pat && and (B.zipWith same pat s)
    same p w = if p == W8.DIGIT_0 then isDigit w else p == w

    int start n = B.foldl' (\acc w -> acc * 10 + fromIntegral (w - W8.DIGIT_0)) (0 :: Int) . B.take n . B.drop start

-- | The type of seconds has 12 decimal digits. More than that is an error,
-- not a rounding.
picoseconds :: ByteString -> Either String Pico
picoseconds digits
    | B.length significant > 12 = Left "The fraction of a second has more than 12 digits"
    | otherwise = Right (MkFixed (byteStringToInteger significant * 10 ^ (12 - B.length significant)))
  where
    significant = B.dropWhileEnd (== W8.DIGIT_0) digits

-------------------------------------------------------------------------------
-- Text and bytes
-------------------------------------------------------------------------------

-- | The text of an identifier, given the bytes that
-- 'Data.Fred.Internal.Syntax.isNameByte' accepts.
identifier :: ByteString -> Either String Text
identifier s
    | B.all (< 0x80) s = Right (unsafeDecodeASCII s)
    | otherwise = case TE.decodeUtf8' s of
        Left e -> Left (show e)
        Right t -> case T.find (\c -> c >= '\x80' && not (validNonASCII c)) t of
            Nothing -> Right t
            Just c  -> Left ("Unexpected character " ++ show c)

-- | The text of a raw string, given what is between the fences.
rawString :: ByteString -> Either String Text
rawString body
    | B.any control body = Left "Unexpected control character in a raw string"
    | B.elem W8.CR body, loneCR body = Left "Unexpected carriage return in a raw string"
    | B.elem W8.LF body = multiline (if B.elem W8.CR body then B.filter (/= W8.CR) body else body) >>= decode
    | otherwise = decode body
  where
    decode = either (Left . show) Right . TE.decodeUtf8'
    control w = w < 0x20 && w /= W8.TAB && w /= W8.LF && w /= W8.CR
    loneCR s = any (\i -> B.indexMaybe s (i + 1) /= Just W8.LF) (B.elemIndices W8.CR s)

-- | The content of a raw string of more than one line: without the line breaks
-- next to the fences and the indentation of the closing one.
multiline :: ByteString -> Either String ByteString
multiline body = case B8.uncons body of
    Just ('\n', content)
        | not (blank indentation) -> Left "The closing fence of a raw string must be on its own line"
        | B.length content == B.length indentation -> Right B.empty
        | otherwise -> B.concat . intersperse "\n" <$> traverse unindent (B8.split '\n' (B.dropEnd (B.length indentation + 1) content))
      where
        indentation = B.takeWhileEnd (/= W8.LF) content
        unindent line
            | Just text <- B.stripPrefix indentation line = Right text
            | blank line                                  = Right B.empty
            | otherwise = Left "A line of a raw string has less indentation than the closing fence"
    _ -> Left "A raw string with line breaks must start with one"
  where
    blank = B.all (\w -> w == W8.SPACE || w == W8.TAB)

-- | The bytes of a base64 literal, given what is between the quotes.
bytes :: ByteString -> Either String ByteString
bytes = maybe (Left "Invalid base64") Right . decodeBase64 . B.filter (not . space)
  where
    space w = w == W8.SPACE || w == W8.TAB || w == W8.LF || w == W8.CR
