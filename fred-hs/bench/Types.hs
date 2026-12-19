{-# LANGUAGE DeriveAnyClass #-}
{-# LANGUAGE DeriveGeneric #-}
{-# LANGUAGE DerivingStrategies #-}
{-# LANGUAGE TemplateHaskell #-}

-- | Types with the same instances of both packages: the ones of 'Twitter' from
-- "GHC.Generics", and the ones of 'Canada' from Template Haskell.
module Types (Twitter, Canada) where

import Control.DeepSeq (NFData)
import Data.Text (Text)
import GHC.Generics (Generic)

import qualified Data.Aeson as A
import qualified Data.Aeson.TH as A
import qualified Data.Fred as F
import qualified Data.Fred.TH as F

newtype Twitter = Twitter { statuses :: [Status] }
  deriving stock (Generic)
  deriving anyclass (NFData, A.FromJSON, F.FromFRED)

instance A.ToJSON Twitter where toEncoding = A.genericToEncoding A.defaultOptions
instance F.ToFRED Twitter where toEncoding = F.genericToEncoding F.defaultOptions

data Status = Status
    { created_at :: !Text
    , id :: !Integer
    , text :: !Text
    , source :: !Text
    , truncated :: !Bool
    , in_reply_to_status_id :: !(Maybe Integer)
    , in_reply_to_screen_name :: !(Maybe Text)
    , user :: !User
    , retweet_count :: !Int
    , favorite_count :: !Int
    , favorited :: !Bool
    , lang :: !Text
    }
  deriving stock (Generic)
  deriving anyclass (NFData, A.FromJSON, F.FromFRED)

instance A.ToJSON Status where toEncoding = A.genericToEncoding A.defaultOptions
instance F.ToFRED Status where toEncoding = F.genericToEncoding F.defaultOptions

data User = User
    { name :: !Text
    , screen_name :: !Text
    , location :: !Text
    , description :: !Text
    , url :: !(Maybe Text)
    , followers_count :: !Int
    , friends_count :: !Int
    , verified :: !Bool
    , profile_image_url :: !Text
    }
  deriving stock (Generic)
  deriving anyclass (NFData, A.FromJSON, F.FromFRED)

instance A.ToJSON User where toEncoding = A.genericToEncoding A.defaultOptions
instance F.ToFRED User where toEncoding = F.genericToEncoding F.defaultOptions

newtype Canada = Canada { features :: [Feature] }
  deriving stock (Generic)
  deriving anyclass (NFData)

newtype Feature = Feature { geometry :: Geometry }
  deriving stock (Generic)
  deriving anyclass (NFData)

newtype Geometry = Geometry { coordinates :: [[(Double, Double)]] }
  deriving stock (Generic)
  deriving anyclass (NFData)

A.deriveJSON A.defaultOptions ''Geometry
F.deriveFRED F.defaultOptions ''Geometry
A.deriveJSON A.defaultOptions ''Feature
F.deriveFRED F.defaultOptions ''Feature
A.deriveJSON A.defaultOptions ''Canada
F.deriveFRED F.defaultOptions ''Canada
