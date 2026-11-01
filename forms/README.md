======
Reform
======

A simple human-friendly FRED representation of HTML forms. Can be used to construct
Django and WTForms forms.

Example
=======


```fred
- config: 
{
    required: true
}

- form: 
{
    E-mail: e-mail {}
    Password: password {}
    "Save password? [keep]": boolean true
    submit: [["Register"] ["Login"]]
}
```

```fred
- config: 
{
    required: true
    fields: $lower
    method: "GET"
    validators: {
        school-id: regex $(\d{2}\/?\d{7-8})
    }
}

- form: 
{
    Name: placeholder "Type your name here"
    E-mail: e-mail {}
    "School id": string {}
    "Favorite languages [lang]": radio [
        > "Python"
        _ "Javascript"
        _ "Haskell"
        _ "Java"
    ] 
    btn: actions ["Cancel" "Send"]
}
```

JSON
====

```

```