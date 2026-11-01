================
Grail data types
================

Grail type declarations are eventually encoded into Glue structures ASTs. The 
Grail compiler consume those data structures and eventually emit the code 
necessary to instantiate those types in the target language. 


#...

::

    $grail.types.Enum {
        name = Bool
        choices = [ True, False ]
    }




    $grail.types.Tuple (<grail:#Int>, <grail:#Float>)

    $types.Union {
        name = Point
        fields = [
            x: <grail:#Int>
            y: <grail:#Float>
        ]
    }
        options = [
            Some: <grail:#String> 
            Null: <grail:#>
        ]
    }