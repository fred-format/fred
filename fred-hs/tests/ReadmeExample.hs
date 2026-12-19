{-# LANGUAGE DeriveGeneric #-}
{-# LANGUAGE OverloadedStrings #-}

-- | The examples of README.md. A test compares each block between two lines of
-- dashes with the file, so change both together.
module ReadmeExample (tests) where

import qualified Data.ByteString.Lazy.Char8 as L
import qualified Data.Text as T
import qualified Data.Text.IO as T
import Test.Tasty (TestTree, testGroup)
import Test.Tasty.HUnit

-- ---- service
import Data.ByteString (ByteString)
import Data.Fred
import Data.Text (Text)
import Data.Time (UTCTime)
import GHC.Generics (Generic)

data Level = Debug | Warn
    deriving (Show, Generic)

data Check = Http { path :: Text } | Tcp Int | None
    deriving (Show, Generic)

data Service = Service
    { name    :: Text
    , level   :: Level
    , started :: UTCTime
    , key     :: ByteString
    , ports   :: [Int]
    , check   :: Check
    } deriving (Show, Generic)

instance FromFRED Level
instance FromFRED Check
instance FromFRED Service

instance ToFRED Level
instance ToFRED Check
instance ToFRED Service where
    toEncoding = genericToEncoding defaultOptions -- in the order of the fields
-- ----

input, output :: L.ByteString
input = L.unlines
    [ "{"
    , "  name: \"api\""
    , "  level: .Warn"
    , "  started: 2026-12-11T03:00:00Z   // a date, without quotes"
    , "  key: #\"aGVsbG8=\""
    , "  ports: [80, 0x1F90]"
    , "  check: Http {path: \"/health\"}"
    , "}"
    ]
output = L.concat
    [ "{name:\"api\",level:\"Warn\",started:2026-12-11T03:00:00Z,"
    , "key:#\"aGVsbG8=\",ports:[80,8080],check:Http {path:\"/health\"}}"
    ]

tests :: TestTree
tests = testGroup "README"
    [ testCase "decode" $ case eitherDecode input of
        Left message  -> assertFailure message
        Right service -> do
            started service @?= read "2026-12-11 03:00:00 UTC"
            key service @?= "hello"
            ports service @?= [80, 8080]
            show (check service) @?= "Http {path = \"/health\"}"
    , testCase "encode" $ fmap (encodeWith defaultEncodeOptions { bareKeys = True }) (eitherDecode input :: Either String Service)
        @?= Right output
    , testCase "the text is the one of this file" $ do
        readme <- T.readFile "README.md"
        source <- T.readFile "tests/ReadmeExample.hs"
        let marker = T.replicate 4 "-"
            block = case T.splitOn ("-- " <> marker) source of
                _ : t : _ -> T.strip (T.drop (T.length " service") t)
                _         -> ""
        assertBool "the block is empty" (not (T.null block))
        mapM_ (\t -> assertBool ("not in README.md: " ++ T.unpack t) (t `T.isInfixOf` readme))
            [block, text input, text output]
    ]
  where
    text = T.strip . T.pack . L.unpack
