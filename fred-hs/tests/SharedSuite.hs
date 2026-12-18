{-# LANGUAGE OverloadedStrings #-}

-- | The suites that every implementation of FRED runs. They are in the folder
-- @test-suite@ of the repository, outside this package.
module SharedSuite (getTests) where

import Control.Monad (forM, forM_, unless)
import Data.Char (isSpace)
import Data.Fred
import Data.List (isPrefixOf, isSuffixOf, sort)
import Data.Maybe (fromMaybe)
import System.Directory (doesDirectoryExist, listDirectory)
import System.Environment (lookupEnv)
import System.FilePath (replaceExtension, (</>))
import System.IO (hPutStrLn, stderr)
import Test.Tasty (TestTree, testGroup)
import Test.Tasty.HUnit

import qualified Data.ByteString as B
import qualified Data.Text as T
import qualified Data.Text.IO as T

import Envelope

data Expected
    = Invalid
    | Valid               -- ^ with a value that the suite does not give
    | Value FilePath      -- ^ the file with the value

-- | The cases that RFC 8259 leaves to the implementation, and that are errors
-- here as in @aeson@: text that is not UTF-8, a byte order mark, and escapes of
-- surrogates without a pair, which 'T.Text' cannot hold.
rejected :: [String]
rejected =
    [ "i_object_key_lone_2nd_surrogate.json"
    , "i_string_1st_surrogate_but_2nd_missing.json"
    , "i_string_1st_valid_surrogate_2nd_invalid.json"
    , "i_string_UTF-16LE_with_BOM.json"
    , "i_string_UTF-8_invalid_sequence.json"
    , "i_string_UTF8_surrogate_U+D800.json"
    , "i_string_incomplete_surrogate_and_escape_valid.json"
    , "i_string_incomplete_surrogate_pair.json"
    , "i_string_incomplete_surrogates_escape_valid.json"
    , "i_string_invalid_lonely_surrogate.json"
    , "i_string_invalid_surrogate.json"
    , "i_string_invalid_utf-8.json"
    , "i_string_inverted_surrogates_U+1D11E.json"
    , "i_string_iso_latin_1.json"
    , "i_string_lone_second_surrogate.json"
    , "i_string_lone_utf8_continuation_byte.json"
    , "i_string_not_in_unicode_range.json"
    , "i_string_overlong_sequence_2_bytes.json"
    , "i_string_overlong_sequence_6_bytes.json"
    , "i_string_overlong_sequence_6_bytes_null.json"
    , "i_string_truncated-utf-8.json"
    , "i_string_utf16BE_no_BOM.json"
    , "i_string_utf16LE_no_BOM.json"
    , "i_structure_UTF-8_BOM_empty_object.json"
    ]

-- | The valid documents that a 'Value' cannot hold: an exponent outside the
-- range of 'Int', the limit of @Scientific@ and of @aeson@.
unrepresentable :: [String]
unrepresentable = ["i_number_huge_exp.json"]

-- | The tests, or a note if the folder is not there, as in the package that
-- Hackage has. The variable FRED_TEST_SUITE has its path, and makes it
-- an error when there is nothing there.
getTests :: IO [TestTree]
getTests = do
    path <- lookupEnv "FRED_TEST_SUITE"
    let root = fromMaybe "../test-suite" path
    exists <- doesDirectoryExist root
    case path of
        _ | exists  -> (: []) . testGroup "shared suites" <$> suites root
        Just _      -> fail ("FRED_TEST_SUITE: there is no folder " ++ root)
        Nothing     -> [] <$ hPutStrLn stderr "The shared suites do not run: there is no folder ../test-suite."

suites :: FilePath -> IO [TestTree]
suites root = do
    validFred <- filter (not . null) . map (takeWhile (not . isSpace) . takeWhile (/= '#')) . lines . T.unpack
        <$> T.readFile (root </> "json/valid-fred.txt")
    let json name
            | name `elem` validFred   = Valid
            | name `elem` rejected ++ unrepresentable = Invalid
            | "n_" `isPrefixOf` name  = Invalid
            | otherwise               = Valid
        simd name = if name `elem` simdValid then Valid else Invalid
    sequence
        [ group "fred/valid" ".fred" (\name -> Value (root </> "fred/valid" </> replaceExtension name ".json"))
        , group "fred/invalid" ".fred" (const Invalid)
        , group "json/jsontestsuite/test_parsing" ".json" json
        , group "json/simd-json/pass" ".json" (const Valid)
        , group "json/simd-json/fail" ".json" simd
        , group "json/simd-json/crash" ".json" simd
        ]
  where
    group folder extension expected = do
        names <- sort . filter (extension `isSuffixOf`) <$> listDirectory (root </> folder)
        cases <- forM names $ \name -> do
            document <- B.readFile (root </> folder </> name)
            pure (testCase name (check document (expected name)))
        pure (testGroup folder (testCase "has cases" (not (null names) @? "no files") : cases))

-- | The documents that the parser of simd-json rejects, or that made it crash.
-- The ones here are valid: some for JSON too, with numbers too large for that
-- parser, and some for the commas, keys and numbers of FRED.
simdValid :: [String]
simdValid =
    [ "fail01_EXCLUDE.json"
    , "fail03.json"
    , "fail04.json"
    , "fail09.json"
    , "fail14.json"
    , "fail18_EXCLUDE.json"
    , "fail39_EXCLUDE.json"
    , "fail40_s64boverflow.json"
    , "fail41_toolarge.json"
    , "fail55.json"
    , "fail56.json"
    , "fail60.json"
    , "fail69.json"
    , "crash000003.json"
    , "crash000030.json"
    , "crash000035.json"
    , "crash000036.json"
    ]

check :: B.ByteString -> Expected -> Assertion
check document expected = forM_ inputs $ \(name, decoder) -> case (expected, decoder document) of
    (Invalid, Left _)   -> pure ()
    (Invalid, Right v)  -> assertFailure (name ++ ": accepts an invalid document: " ++ show v)
    (_, Left e)         -> assertFailure (name ++ ": " ++ e)
    (Valid, Right v)    -> roundTrip v
    (Value file, Right v) -> do
        want <- eitherDecodeFileStrict file
        assertEqual name (normalizeTimes <$> want) (Right (toEnvelope v))
        roundTrip v

roundTrip :: Value -> Assertion
roundTrip v = forM_ [encode v, encodeWith defaultEncodeOptions { bareKeys = True } v, encode (fmap toFRED (Just v))] $ \text ->
    unless (eitherDecode text == Right v) $ assertFailure ("wrong round trip: " ++ show text)
