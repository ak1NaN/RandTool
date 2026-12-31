"""Create FL's minimal native effects browser entry, without project content."""
from pathlib import Path
from struct import pack
name=("RE RAND Tool\0").encode("utf-16le")
wrapper=pack("<13I",0,0,2,*([0]*10))
data=b"\xc7\x0711.5.5\0\x1c\x01\xc9"+bytes([len(name)])+name+b"\xd4\x34"+wrapper
preset=b"FLhd"+pack("<IHHH",6,48,2,48)+b"FLdt"+pack("<I",len(data))+data
root=Path(__file__).resolve().parent/"assets"
root.mkdir(exist_ok=True)
(root/"RE RAND Tool.fst").write_bytes(preset)
(root/"Plugin.nfo").write_bytes(b"ps_vendorname=ak1NaN")
