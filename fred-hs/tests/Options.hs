{-# LANGUAGE NoImplicitPrelude #-}

module Options (module Options) where

import Prelude.Compat

import Data.Fred.Types
import Data.Char

optsDefault :: Options
optsDefault = defaultOptions
              { fieldLabelModifier     = map toLower
              , constructorTagModifier = map toLower
              }

opts2ElemArray :: Options
opts2ElemArray = optsDefault
                 { allNullaryToStringTag = False
                 , sumEncoding     = TwoElemArray
                 }

optsUnwrapUnaryRecords :: Options
optsUnwrapUnaryRecords = optsDefault
                         { unwrapUnaryRecords = True
                         }

optsTaggedObject :: Options
optsTaggedObject = optsDefault
                   { allNullaryToStringTag = False
                   , sumEncoding           = defaultTaggedObject
                   }

optsTaggedValue :: Options
optsTaggedValue = optsDefault
                  { allNullaryToStringTag = False }

optsObjectWithSingleField :: Options
optsObjectWithSingleField = optsDefault
                            { allNullaryToStringTag = False
                            , sumEncoding           = ObjectWithSingleField
                            }

optsOmitNothingFields :: Options
optsOmitNothingFields = optsDefault
                        { omitNothingFields = True
                        }

optsUntaggedValue :: Options
optsUntaggedValue = optsDefault
    { sumEncoding = UntaggedValue
    }

optsTagSingleConstructors :: Options
optsTagSingleConstructors = optsDefault
                            { tagSingleConstructors = True
                            , allNullaryToStringTag = False
                            , sumEncoding           = defaultTaggedObject
                            }

optsOptionField :: Options
optsOptionField = optsDefault
                  { fieldLabelModifier = const "field"
                  , omitNothingFields = True
                  }

optsRejectUnknownFields :: Options
optsRejectUnknownFields = optsDefault
                          { rejectUnknownFields = True
                          , sumEncoding         = defaultTaggedObject
                          }

optsRejectUnknownFieldsTagged :: Options
optsRejectUnknownFieldsTagged = optsDefault
                                { rejectUnknownFields = True
                                , tagSingleConstructors = True
                                , sumEncoding           = defaultTaggedObject
                                }
