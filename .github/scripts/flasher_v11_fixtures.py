# Exact verified WP53 fixed region bytes; test fixture only.
import base64,zlib
FIXED = {'partitions.bin': 'eNpbFcDIxDCBgYEhgIEhr6yYAR2sCmBkYHgAZCgwMOSXJKYkliSiyTMIMDAA1TCIMCQWFBhg6mcQZGAQhckbYjG/iYFBE8gSYyguyExLK8aQZ2ZgsGcA2ZGcX5SaUppbgCz/+vV/FDBdd53+j6IFIroJuy6qHEjL/j8KRsEoGAWjYBSMglEwCkbBKIADAHinQwE=', 'boot_app0.bin': 'eNrt18ERABAQBLBVm4cWjWZPBfyZpIu0JHWwZh8FAAAAPC+X/wMAAAB/2BRE15s='}
def fixed(name): return zlib.decompress(base64.b64decode(FIXED[name]))
