{-# LANGUAGE LambdaCase #-}
{-# LANGUAGE OverloadedStrings #-}

-- | The JSON representation of the shared suite (Appendix B of the
-- specification), for the values that JSON does not have.
module Envelope (toEnvelope, normalizeTimes, chunksOf, inputs) where

import Data.Char (isDigit)
import Data.Fred
import Data.Fred.Encoding (encodingToLazyByteString)
import Data.Text (Text)

import qualified Data.ByteString as B
import qualified Data.ByteString.Lazy as L
import qualified Data.Fred.KeyMap as KM
import qualified Data.Text as T
import qualified Data.Text.Encoding as TE

toEnvelope :: Value -> Value
toEnvelope = \case
    Array xs     -> Array (fmap toEnvelope xs)
    Object o     -> Object (fmap toEnvelope o)
    NonFinite x  -> literal "$float" (NonFinite x)
    Temporal t   -> literal (temporalKey t) (Temporal t)
    Bytes b      -> object ["$bytes" .= T.dropEnd 1 (T.drop 2 (text (Bytes b)))]
    Tag t m v    -> object $ ["$tag" .= t, "$value" .= toEnvelope v] ++ ["$meta" .= fmap toEnvelope m | not (KM.null m)]
    v            -> v
  where
    literal key v = object [key .= text v]
    text = TE.decodeUtf8 . L.toStrict . encodingToLazyByteString . toEncoding
    temporalKey = \case
        Date _           -> "$date"
        Time _           -> "$time"
        LocalDateTime _  -> "$datetime"
        OffsetDateTime _ -> "$datetime"

-- | The suite keeps the text of the times. Reduce them to the form that the
-- encoder writes: no zeros at the end of a fraction, and Z for the offset 0.
normalizeTimes :: Value -> Value
normalizeTimes = \case
    Array xs -> Array (fmap normalizeTimes xs)
    Object o | [(k, String t)] <- KM.toList o, k `elem` ["$time", "$datetime"] -> object [k .= time (T.toUpper t)]
             | otherwise -> Object (fmap normalizeTimes o)
    v        -> v

time :: Text -> Text
time t = whole <> dropZeros fraction <> offset
  where
    (whole, rest) = T.break (== '.') (T.take (T.length t - T.length suffix) t)
    (fraction, _) = T.span (\c -> c == '.' || isDigit c) rest
    dropZeros = T.dropWhileEnd (== '.') . T.dropWhileEnd (== '0')
    -- Only a date-time has an offset, after the 8 digits of the time.
    suffix = case T.breakOn "T" t of
        (_, "") -> ""
        (_, dt) -> T.dropWhile (\c -> isDigit c || c == '.') (T.drop 9 dt)
    offset = if suffix `elem` ["Z", "+00:00", "-00:00"] then "Z" else suffix

-- | Lazy bytes in chunks of a size.
chunksOf :: Int -> B.ByteString -> L.ByteString
chunksOf n = L.fromChunks . go
  where
    go b | B.null b  = []
         | otherwise = let (x, y) = B.splitAt n b in B.copy x : go y

-- | The ways to decode a document.
inputs :: FromFRED a => [(String, B.ByteString -> Either String a)]
inputs =
    [ ("strict", eitherDecodeStrict)
    , ("chunks of 1", eitherDecode . chunksOf 1)
    , ("chunks of 7", eitherDecode . chunksOf 7)
    , ("text", \b -> either (Left . show) eitherDecodeStrictText (TE.decodeUtf8' b))
    ]
