module Data.Fred.Parser.Time (
    run,
    FT.parseDay,
    FT.parseMonth,
    FT.parseQuarter,
    FT.parseQuarterOfYear,
    FT.parseLocalTime,
    FT.parseTimeOfDay,
    FT.parseUTCTime,
    FT.parseZonedTime,
) where

import Data.Text (Text)

import qualified Data.Fred.Types.Internal as Fred
import qualified Data.Time.FromText as FT

type Parser a = Text -> Either String a

-- | Run a @text-iso8601@ parser as a parser of this package.
run :: Parser a -> Text -> Fred.Parser a
run f t = case f t of
    Left err -> fail $ "could not parse date: " ++ err
    Right r  -> return r
{-# INLINE run #-}
