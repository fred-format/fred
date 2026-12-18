-- | Like @<https://hackage.haskell.org/package/aeson-qq/docs/Data-Fred-QQ.html Data.Fred.QQ>@ but without interpolation.
module Data.Fred.QQ.Simple (fredQQ) where

import           Data.Fred
import qualified Data.Text                  as T
import qualified Data.Text.Encoding         as TE
import           Language.Haskell.TH
import           Language.Haskell.TH.Quote
import           Language.Haskell.TH.Syntax (Lift (..))

-- | Converts a string representation of a JSON value into 'Data.Fred.Value' at compile-time.
--
-- @
-- {-\# LANGUAGE QuasiQuotes \#-}
--
-- import Data.Fred (Value)
-- import Data.Fred.QQ.Simple
--
-- joe :: 'Value'
-- joe = [fredQQ|{ "name": \"Joe\", "age": 12 }|]
-- @
fredQQ :: QuasiQuoter
fredQQ = QuasiQuoter
    { quoteExp  = fredExp
    , quotePat  = const $ error "No quotePat defined for fredQQ"
    , quoteType = const $ error "No quoteType defined for fredQQ"
    , quoteDec  = const $ error "No quoteDec defined for fredQQ"
    }

fredExp :: String -> ExpQ
fredExp txt =
  case eitherDecodeStrict $ TE.encodeUtf8 $ T.pack txt of
    Left err  -> error $ "Error in fredExp: " ++ show err
    Right val -> lift (val :: Value)
