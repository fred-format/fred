{-# LANGUAGE NoImplicitPrelude #-}

module Main (main) where

import Prelude.Compat

import Test.Tasty (defaultMain, testGroup)
import qualified DataFamilies.Properties as DF
import qualified Deriving
import qualified FredSpec
import qualified Hostile
import qualified Properties
import qualified SharedSuite
import qualified UnitTests

main :: IO ()
main = do
    shared <- SharedSuite.getTests
    defaultMain (testGroup "tests" ([DF.tests, Properties.tests, UnitTests.tests, Deriving.tests, FredSpec.tests, Hostile.tests] ++ shared))
