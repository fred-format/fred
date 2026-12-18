{-# LANGUAGE DeriveDataTypeable #-}
{-# LANGUAGE DeriveGeneric #-}
{-# LANGUAGE TemplateHaskellQuotes #-}
-- | The scalars that FRED has and JSON lacks: the special floats and the
-- dates.
module Data.Fred.Types.Scalar (
    NonFinite (..),
    toNonFinite,
    fromNonFinite,
    Temporal (..),
) where

import           Control.DeepSeq     (NFData (..))
import           Data.Data           (Data)
import           Data.Fixed          (Fixed (..))
import           Data.Function       (on)
import           Data.Hashable       (Hashable (..))
import           Data.Time           (Day (..), LocalTime (..), TimeOfDay (..), TimeZone (..), ZonedTime (..), minutesToTimeZone)
import           GHC.Generics        (Generic)

import qualified Language.Haskell.TH.Syntax as TH
import qualified Test.QuickCheck            as QC

-- | The numbers that 'Data.Scientific.Scientific' cannot hold.
--
-- As a value in a tree, 'NaN' is equal to itself.
data NonFinite
    = NegInfinity  -- ^ @-inf@
    | PosInfinity  -- ^ @inf@
    | NaN          -- ^ @nan@
  deriving (Eq, Ord, Show, Read, Enum, Bounded, Data, Generic)

-- | The special value that a float is, if it is one.
toNonFinite :: RealFloat a => a -> Maybe NonFinite
toNonFinite x
    | isNaN x      = Just NaN
    | isInfinite x = Just (if x > 0 then PosInfinity else NegInfinity)
    | otherwise    = Nothing
{-# INLINE toNonFinite #-}

fromNonFinite :: RealFloat a => NonFinite -> a
fromNonFinite NegInfinity = -1 / 0
fromNonFinite PosInfinity = 1 / 0
fromNonFinite NaN         = 0 / 0

instance NFData NonFinite where
    rnf x = x `seq` ()

instance Hashable NonFinite where
    hashWithSalt s = hashWithSalt s . fromEnum

instance TH.Lift NonFinite where
    lift NegInfinity = [| NegInfinity |]
    lift PosInfinity = [| PosInfinity |]
    lift NaN         = [| NaN |]
    liftTyped = TH.unsafeCodeCoerce . TH.lift

instance QC.Arbitrary NonFinite where
    arbitrary = QC.arbitraryBoundedEnum

instance QC.CoArbitrary NonFinite where
    coarbitrary = QC.coarbitrary . fromEnum

-- | A date, a time of day, or both, with the types of the @time@ package.
--
-- Two date-times with an offset are equal when both the local time and the
-- offset are. The name of the time zone does not count.
data Temporal
    = Date !Day                  -- ^ @2026-12-18@
    | Time !TimeOfDay            -- ^ @12:30:00@
    | LocalDateTime !LocalTime   -- ^ @2026-12-18T12:30:00@
    | OffsetDateTime !ZonedTime  -- ^ @2026-12-18T12:30:00-03:00@
  deriving (Show, Read, Data, Generic)

-- | The parts that define a value: kind, day, time, and minutes of offset.
type Parts = (Int, Integer, (Int, Int, Integer), Int)

parts :: Temporal -> Parts
parts t = case t of
    Date d                                                -> (0, day d, (0, 0, 0), 0)
    Time c                                                -> (1, 0, clock c, 0)
    LocalDateTime (LocalTime d c)                         -> (2, day d, clock c, 0)
    OffsetDateTime (ZonedTime (LocalTime d c) (TimeZone o _ _)) -> (3, day d, clock c, o)
  where
    day = toModifiedJulianDay
    clock (TimeOfDay h m (MkFixed s)) = (h, m, s)

fromParts :: Parts -> Temporal
fromParts (kind, d, (h, m, s), o) = case kind of
    0 -> Date day
    1 -> Time clock
    2 -> LocalDateTime (LocalTime day clock)
    _ -> OffsetDateTime (ZonedTime (LocalTime day clock) (minutesToTimeZone o))
  where
    day = ModifiedJulianDay d
    clock = TimeOfDay h m (MkFixed s)

instance Eq Temporal where
    (==) = (==) `on` parts

instance Ord Temporal where
    compare = compare `on` parts

instance NFData Temporal where
    rnf = rnf . parts

instance Hashable Temporal where
    hashWithSalt s = hashWithSalt s . parts

instance TH.Lift Temporal where
    lift t = [| fromParts p |]
      where p = parts t
    liftTyped = TH.unsafeCodeCoerce . TH.lift

-- | Only values that have a literal in FRED.
instance QC.Arbitrary Temporal where
    arbitrary = do
        kind <- QC.chooseInt (0, 3)
        -- 0000-01-01 and 9999-12-31
        d <- QC.chooseInteger (-678941, 2973483)
        h <- QC.chooseInt (0, 23)
        m <- QC.chooseInt (0, 59)
        s <- QC.chooseInteger (0, 60)
        fraction <- QC.oneof [pure 0, (* 1000000000) <$> QC.chooseInteger (0, 999), QC.chooseInteger (0, 999999999999)]
        o <- QC.oneof [pure 0, QC.chooseInt (-1439, 1439)]
        pure (fromParts (kind, d, (h, m, s * 1000000000000 + fraction), o))

instance QC.CoArbitrary Temporal where
    coarbitrary = QC.coarbitrary . parts

instance QC.Function Temporal where
    function = QC.functionMap parts fromParts
