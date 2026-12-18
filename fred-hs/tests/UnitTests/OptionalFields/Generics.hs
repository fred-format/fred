{-# LANGUAGE TypeApplications #-}
{-# OPTIONS_GHC -Wno-orphans #-}

module UnitTests.OptionalFields.Generics (omitGenerics) where

import UnitTests.OptionalFields.Common

-------------------------------------------------------------------------------
-- Ordinary
-------------------------------------------------------------------------------

instance ToFRED RecordA where
  toFRED = genericToFRED omittingOptions
  toEncoding = genericToEncoding omittingOptions

instance FromFRED RecordA where
  parseFRED = genericParseFRED omittingOptions

instance ToFRED RecordB where
  toFRED = genericToFRED nonOmittingOptions
  toEncoding = genericToEncoding nonOmittingOptions

instance FromFRED RecordB where
  parseFRED = genericParseFRED nonOmittingOptions

instance ToFRED RecordC where
  toFRED = genericToFRED defaultOptions
  toEncoding = genericToEncoding defaultOptions

instance FromFRED RecordC where
  parseFRED = genericParseFRED defaultOptions

-------------------------------------------------------------------------------
-- Higher
-------------------------------------------------------------------------------

instance ToFRED1 HRecordA where
  liftToFRED = genericLiftToFRED omittingOptions
  liftToEncoding = genericLiftToEncoding omittingOptions

instance FromFRED1 HRecordA where
  liftParseFRED = genericLiftParseFRED omittingOptions

instance ToFRED a => ToFRED (HRecordA a) where
  toFRED = toFRED1
  toEncoding = toEncoding1

instance FromFRED a => FromFRED (HRecordA a) where
    parseFRED = parseFRED1


instance ToFRED1 HRecordB where
  liftToFRED = genericLiftToFRED nonOmittingOptions
  liftToEncoding = genericLiftToEncoding nonOmittingOptions

instance FromFRED1 HRecordB where
  liftParseFRED = genericLiftParseFRED nonOmittingOptions

instance ToFRED a => ToFRED (HRecordB a) where
  toFRED = toFRED1
  toEncoding = toEncoding1

instance FromFRED a => FromFRED (HRecordB a) where
    parseFRED = parseFRED1


instance ToFRED1 HRecordC where
  liftToFRED = genericLiftToFRED defaultOptions
  liftToEncoding = genericLiftToEncoding defaultOptions

instance FromFRED1 HRecordC where
  liftParseFRED = genericLiftParseFRED defaultOptions

instance ToFRED a => ToFRED (HRecordC a) where
  toFRED = toFRED1
  toEncoding = toEncoding1

instance FromFRED a => FromFRED (HRecordC a) where
    parseFRED = parseFRED1

-------------------------------------------------------------------------------
-- Tests
-------------------------------------------------------------------------------

omitGenerics :: TestTree
omitGenerics = testGroup "Omit optional fields (Generics)"
  [ testGroup "ordinary"
    [ testGroup "omitNothingFields = True"
      [ testCase "JSON should include non-optional value." $ encodeCase helloWorldRecA helloWorldObj
      , testCase "JSON should not include optional value." $ encodeCase helloRecA helloObj
      , testCase "JSON decode including non-optional value" $ decodeCase helloWorldRecA helloWorldObj
      , testCase "JSON decode not including optional value" $ decodeCase helloRecA helloObj
      , testCase "JSON decode including optional value" $ decodeCase helloRecA helloNullObj
      , testCase "JSON decode including optional value 2" $ counterCase (Proxy @RecordA) helloNullObj2
      ]
    , testGroup "omitNothingFields = False"
      [ testCase "JSON should include non-optional value." $ encodeCase helloWorldRecB helloWorldObj
      , testCase "JSON should include optional value." $ encodeCase helloRecB helloNullObj
      , testCase "JSON decode including non-optional value" $ decodeCase helloWorldRecB helloWorldObj
      , testCase "JSON decode not including optional value" $ counterCase (Proxy @RecordB) helloObj
      , testCase "JSON decode including optional value" $ decodeCase helloRecB helloNullObj
      , testCase "JSON decode including optional value 2" $ counterCase (Proxy @RecordB) helloNullObj2 -- fails because Default instance expects only numbers
      ]
    , testGroup "defaultOptions"
      [ testCase "JSON should include non-optional value." $ encodeCase helloWorldRecC helloWorldObj
      , testCase "JSON should include optional value." $ encodeCase helloRecC helloNullObj
      , testCase "JSON decode including non-optional value" $ decodeCase helloWorldRecC helloWorldObj
      , testCase "JSON decode not including optional value" $ decodeCase helloRecC helloObj
      , testCase "JSON decode including optional value" $ decodeCase helloRecC helloNullObj
      , testCase "JSON decode including optional value 2" $ counterCase (Proxy @RecordC) helloNullObj2
      ]
    ]
  , testGroup "higher"
    [ testGroup "omitNothingFields = True, higher"
      [ testCase "JSON should include non-optional value." $ encodeCase helloWorldHRecA helloWorldObj
      , testCase "JSON should not include optional value." $ encodeCase helloHRecA helloObj
      , testCase "JSON decode including non-optional value" $ decodeCase helloWorldHRecA helloWorldObj
      , testCase "JSON decode not including optional value" $ decodeCase helloHRecA helloObj
      , testCase "JSON decode including optional value" $ decodeCase helloHRecA helloNullObj
      , testCase "JSON decode including optional value 2" $ counterCase (Proxy @HRecordA') helloNullObj2
      ]
    , testGroup "omitNothingFields = False, higher"
      [ testCase "JSON should include non-optional value." $ encodeCase helloWorldHRecB helloWorldObj
      , testCase "JSON should include optional value." $ encodeCase helloHRecB helloNullObj
      , testCase "JSON decode including non-optional value" $ decodeCase helloWorldHRecB helloWorldObj
      , testCase "JSON decode not including optional value" $ counterCase (Proxy @HRecordB') helloObj
      , testCase "JSON decode including optional value" $ decodeCase helloHRecB helloNullObj
      , testCase "JSON decode including optional value 2" $ counterCase (Proxy @HRecordB') helloNullObj2
      ]
    , testGroup "defaultOptions, higher"
      [ testCase "JSON should include non-optional value." $ encodeCase helloWorldHRecC helloWorldObj
      , testCase "JSON should include optional value." $ encodeCase helloHRecC helloNullObj
      , testCase "JSON decode including non-optional value" $ decodeCase helloWorldHRecC helloWorldObj
      , testCase "JSON decode not including optional value" $ decodeCase helloHRecC helloObj
      , testCase "JSON decode including optional value" $ decodeCase helloHRecC helloNullObj
      , testCase "JSON decode including optional value 2" $ counterCase (Proxy @HRecordC') helloNullObj2
      ]
    ]
  ]
