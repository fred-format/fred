"""
Reform is a simple library that represents Web forms in a human-friendly 
FRED data structure. 
"""
__version__ = "0.1.0b0"


from .loader import load, load_string
from .form import Form, Field