from flask import Flask, request
from reform import load_string

app = Flask('reform-app')


@app.route('/login/')
def login():
    return render_form('''
    {
        fields: 
        {
            User: {}
            Password: {}
            Login: submit {}
        }
    }
    ''')


def render_form(data):
    form = load_string(data)
    rendered = "\n".join(f'<div>{x.label}: {x}</div>' for x in form)
    return f'<!DOCTYPE html><html><body><form action="/" method="post">{rendered}</form></body></html>'

