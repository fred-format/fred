 use std::iter::Peekable;


#[derive(Debug, Clone)]
enum Token {
    LBrack,
    RBrack,
    LBrace,
    RBrace,
    Null,
    Separator,
    Int(i64),
    Float(f64),
    Bool(bool),
}


fn lex(input: &String) -> Result<Vec<Token>, String> {
    let mut result = Vec::new();
    let mut lineno = 1;
    let mut col = 0;
    let mut it = input.chars().peekable();
    
    while let Some(c) = it.next() {
        col += 1;

        match c {
            // Ignored values and comments
            ' ' | '\t' | ',' => {
                continue;
            }
            '\n' => {
                lineno += 1;
                col = 0;
            }
            ';' => {
                while let Some(c) = it.next() {
                    if c == '\n' {
                        break
                    } 
                }
            }

             // Simple elements
            '[' => {
                result.push(Token::LBrack);
            }
            ']' => {
                result.push(Token::RBrack);
            }
            '{' => {
                result.push(Token::LBrace);
            }
            '}' => {
                it.next();
                result.push(Token::RBrace);
            }
            
            // Numeric values
            '0'...'9' => {
                let n = get_number(c, &mut it);
                match it.peek() {
                    Option::None => {
                        // Integers
                        result.push(Token::Int(n));
                    }
                    Option::Some(&sep) => {
                        match sep {
                            // Floats
                            '.' => {
                                it.next();
                                let dec = get_fractional(&mut it);
                                result.push(Token::Float(n as f64 + dec));
                            }
                            _ => {
                                result.push(Token::Int(n));
                            }
                        }
                    }
                }
            }

            // Strings
            '"' => {
                // TODO
            }

            // Keywords
            't' => {
                if it.next() == Some('r') 
                        && it.next() == Some('u') 
                        && it.next() == Some('e') {
                    result.push(Token::Bool(true));
                } 
                else {
                    return Err(format!("line {}, column {}: unexpected character {}", lineno, col, c));    
                }
            }
            'f' => {
                if it.next() == Some('a') 
                        && it.next() == Some('l') 
                        && it.next() == Some('s') 
                        && it.next() == Some('e') {
                    result.push(Token::Bool(false));
                } 
                else {
                    return Err(format!("line {}, column {}: unexpected false value", lineno, col));    
                }
            }
            'n' => {
                if it.next() == Some('u') 
                        && it.next() == Some('l') 
                        && it.next() == Some('l') {
                    result.push(Token::Null);
                } 
                else {
                    return Err(format!("unexpected character {}", c));    
                }
            }
            '-' => {
                if it.next() == Some('-') 
                        && it.next() == Some('-') {
                    result.push(Token::Separator);
                } 
                else {
                    return Err(format!("unexpected character {}", c));    
                }
            }

            // Error
            _ => {
                return Err(format!("line {}, column {}: unexpected character '{}'", lineno, col, c));
            }
        }
    }
    return Ok(result);
}



fn get_number<T: Iterator<Item = char>>(c: char, iter: &mut Peekable<T>) -> i64 {
    let mut number = c.to_string().parse::<i64>().expect("The caller should have passed a digit.");
    while let Some(Ok(digit)) = iter.peek().map(|c| c.to_string().parse::<i64>()) {
        number = number * 10 + digit;
        iter.next();
    }
    return number;
}

fn get_fractional<T: Iterator<Item = char>>(iter: &mut Peekable<T>) -> f64 {
    let mut number = 0.0;
    while let Some(Ok(digit)) = iter.peek().map(|c| c.to_string().parse::<i64>()) {
        number = number * 0.1 + digit as f64;
        iter.next();
    }
    return number * 0.1;
}


fn main() {
    let data = "
; Comment
FooBar (attr=42) [
    1
    2.0
    true
    false
    null
]
".to_string();
    match lex(&data) {
        Result::Ok(tks) => {
            println!("{:?}", tks);
        }
        Result::Err(e) => {
            println!("Error: {}", e);
        }
    }
}