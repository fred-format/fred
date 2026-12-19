{-# LANGUAGE NoImplicitPrelude #-}

module Main (main) where

import Prelude.Compat

import Test.Tasty (defaultMain, testGroup)
import System.Environment (getArgs)
import qualified Conform
import qualified DataFamilies.Properties as DF
import qualified Deriving
import qualified FredSpec
import qualified Hostile
import qualified Properties
import qualified ReadmeExample
import qualified SharedSuite
import qualified UnitTests

main :: IO ()
main = do
    args <- getArgs
    case args of
        ["conform"] -> Conform.main
        _           -> do
            shared <- SharedSuite.getTests
            defaultMain $ testGroup "tests" $
                [ DF.tests
                , Properties.tests
                , UnitTests.tests
                , Deriving.tests
                , FredSpec.tests
                , Hostile.tests
                , ReadmeExample.tests
                ] ++ shared
