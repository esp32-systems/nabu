#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      run.py
#       Purpose :   Check the adaptor : NHACP, its server, and RetroNET's files, names and disk
#       Date :      28th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 run.py              It needs build/nabu, and its ROM in build/roms.
#
#       A small Z80 program is run in the NABU. It sends the bytes that are put in its memory (by control.py) to the adaptor, and keeps
#       what comes back. So everything goes through the emulated serial link, at its real speed and quickly.
#
#       The bytes are those that NHACP's specification has (github.com/NHACP-IF/NHACP-specification, version 0.1), and NABU-LIB's
#       RetroNET-FileStore.c (github.com/DJSures/NABU-LIB).
#
# *******************************************************************************************
# *******************************************************************************************

import http.server,os,socket,struct,subprocess,sys,tempfile,threading,time

HERE = os.path.dirname(os.path.abspath(__file__))
PROGRAM = os.path.join(HERE,"../../../build/nabu")
sys.path.insert(0,os.path.join(HERE,"../../scripts"))
import control
wrong = 0

def Check(name,ok,why = ""):
    global wrong
    wrong += not ok
    print("{0:<60} {1} {2}".format(name,"ok" if ok else "WRONG","" if ok else why))

def Same(name,seen,want): Check(name,seen == want,"{0}, not {1}".format(seen.hex() if isinstance(seen,bytes) else seen,want.hex() if isinstance(want,bytes) else want))

# *******************************************************************************************
#
#                                       The Z80's program
#
# *******************************************************************************************

LEFT,COUNT,SEND,RECEIVE = 0x2000,0x2002,0x2100,0x6000                                       # To send, how much came, and both of them

RELAY = bytes([
    0,0,0,                                                                                  # (A .nabu file's start)
    0xF3,                               # 1410          di
    0x21,0x00,0x21,                     # 1411          ld hl,SEND
    0x11,0x00,0x60,                     # 1414          ld de,RECEIVE
    0x3E,0x0E,0xD3,0x41,                # 1417  loop:   ld a,14 : out (41h),a       What came first
    0x3E,0x80,0xD3,0x40,                # 141B          ld a,80h : out (40h),a
    0x3E,0x0F,0xD3,0x41,                # 141F          ld a,15 : out (41h),a
    0xDB,0x40,0xE6,0x01,                # 1423          in a,(40h) : and 1
    0x28,0x0A,                          # 1427          jr z,1433
    0xDB,0x80,0x12,0x13,                # 1429          in a,(80h) : ld (de),a : inc de
    0xED,0x53,0x02,0x20,                # 142D          ld (COUNT),de
    0x18,0xE4,                          # 1431          jr loop
    0xED,0x4B,0x00,0x20,                # 1433          ld bc,(LEFT)
    0x78,0xB1,0x28,0xDC,                # 1437          ld a,b : or c : jr z,loop
    0x3E,0x0E,0xD3,0x41,                # 143B          ld a,14 : out (41h),a       Then what is to go
    0x3E,0x40,0xD3,0x40,                # 143F          ld a,40h : out (40h),a
    0x3E,0x0F,0xD3,0x41,                # 1443          ld a,15 : out (41h),a
    0xDB,0x40,0xE6,0x01,                # 1447          in a,(40h) : and 1
    0x28,0xCA,                          # 144B          jr z,loop
    0x7E,0xD3,0x80,0x23,                # 144D          ld a,(hl) : out (80h),a : inc hl
    0x0B,0xED,0x43,0x00,0x20,           # 1451          dec bc : ld (LEFT),bc
    0x18,0xBF ])                        # 1456          jr loop

class NABU:
    def __init__(self,work,*options):
        with open(os.path.join(work,"relay.nabu"),"wb") as f: f.write(RELAY)
        with socket.socket() as s: s.bind(("127.0.0.1",0));port = str(s.getsockname()[1])
        self.process = subprocess.Popen([ PROGRAM,"-storage",work,"-headless","-control",port,"-cycle","0","-load","relay.nabu",*options ],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
        for i in range(50):
            time.sleep(0.1)
            try: self.link = control.Link("tcp:127.0.0.1:" + port);break
            except (OSError,control.ControlError): pass
        else: raise SystemExit("The emulator didn't start")
        time.sleep(0.3)
    def Close(self): self.process.terminate();self.process.wait()

    def Came(self):
        n = struct.unpack("<H",control.ReadMemory(self.link,COUNT,2))[0]
        return n - RECEIVE if n >= RECEIVE else 0
    def Length(self): return struct.unpack("<H",control.ReadMemory(self.link,RECEIVE,2))[0] + 2 if self.Came() >= 2 else 2
    def Ask(self,data,size = 0,seconds = 15):
        """Send it, and wait for this many bytes, or None for as many as the first two say. A little longer, to see that there are no more."""
        self.link.Command("PAUSE")                                                          # The program from its start, with them
        control.WriteMemory(self.link,SEND,data)
        control.WriteMemory(self.link,LEFT,struct.pack("<HH",len(data),0))
        self.link.Command("SETREG","PC","1410");self.link.Command("RESUME")
        start = time.time()
        while time.time() - start < seconds and (control.ReadMemory(self.link,LEFT,2) != b"\0\0" or self.Came() < (self.Length() if size is None else size)): time.sleep(0.005)
        time.sleep(0.05)
        n = self.Came()
        return b"".join(control.ReadMemory(self.link,RECEIVE + at,min(0x1000,n - at)) for at in range(0,n,0x1000))

# *******************************************************************************************
#
#                                              NHACP
#
# *******************************************************************************************

def CRC(data):
    crc = 0xFF
    for b in data:
        crc ^= b
        for i in range(8): crc = ((crc << 1) ^ 0x9B if crc & 0x80 else crc << 1) & 0xFF
    return crc

def String(s): return bytes([ len(s) ]) + s.encode()
def Error(n): return struct.pack("<BHB",0x82,n,0)
OK = b"\x81"
ENOTSUP,ENOENT,EBADF,EACCES,EBUSY,EEXIST,EISDIR,EINVAL,ENFILE,ENOTDIR,ENOTEMPTY,ESRCH,ENSESS,EROFS = 1,3,5,7,8,9,10,11,12,16,17,18,19,21

class Session:
    def __init__(self,nabu,number,crc = False): self.nabu,self.number,self.crc = nabu,number,crc
    def Send(self,request,size = None):
        """The reply, without the length before it. size is 0 if there is none."""
        head = struct.pack("<BBH",0x8F,self.number,len(request) + self.crc)
        data = head + request
        if self.crc: data += bytes([ CRC(data) ])
        got = self.nabu.Ask(data,0 if size == 0 else None)
        if size == 0 or len(got) < 2: return got
        length,body = struct.unpack("<H",got[:2])[0],got[2:]
        if length != len(body): return b"length %d of %d : " % (length,len(body)) + body[:16]
        if self.crc:
            if CRC(body[:-1]) != body[-1]: return b"CRC"
            body = body[:-1]
        return body
    def Open(self,name,flags = 0,want = 0xFF): return self.Send(struct.pack("<BBH",1,want,flags) + String(name))

HELLO = b"\0ACP\1\0\0\0"

def NHACP(nabu,work):
    Same("CRC : the specification's",(CRC(b"The quick brown fox jumps over the lazy dog."),CRC(b"NABU HCCA application communication protocol")),(0xBC,0x53))
    s = Session(nabu,0)
    Same("Without a session",Session(nabu,1).Send(b"\x04"),Error(ESRCH))
    started = s.Send(HELLO)
    Same("The system's session",started[:4] + started[5:],b"\x80\0\1\0NABU EMULATOR")
    a = Session(nabu,0xFF).Send(HELLO)
    Same("A program's",a[:2],b"\x80\1")
    a = Session(nabu,1)
    Same("A session number that is wrong",Session(nabu,5).Send(HELLO),Error(EINVAL))
    Same("Something that isn't NHACP has no reply",Session(nabu,0xFF).Send(b"\0XYZ\1\0\0\0",0),b"")
    b = Session(nabu,0xFF,True)
    Same("One with a CRC",b.Send(b"\0ACP\1\0\1\0")[:2],b"\x80\2");b.number = 2
    day = b.Send(b"\x04")
    Check("The date and time, with a CRC",day[:1] == b"\x85" and abs(time.mktime(time.strptime(day[1:].decode(),"%Y%m%d%H%M%S")) - time.time()) < 5,str(day))
    Same("A request with a bad CRC has no reply",nabu.Ask(b"\x8F\2\2\0\x04\x55"),b"")
    Same("and with none, it has",nabu.Ask(b"\x8F\2\2\0\x04\x00",18)[2:3],b"\x85")

    Same("A file that isn't there",a.Open("nothing.dat"),Error(ENOENT))
    Same("What that means",a.Send(b"\x06\3\0\x40"),b"\x82\3\0\x0CNo such file")
    Same("Cut short",a.Send(b"\x06\3\0\2"),b"\x82\3\0\2No")
    Same("Made",a.Open("dir/new.dat",0x11),b"\x83\0\0\0\0\0")
    data = bytes((i * 7 + i // 256) & 255 for i in range(8192))
    Same("8K written",a.Send(struct.pack("<BBIH",3,0,0,8192) + data),OK)
    Same("and read",a.Send(struct.pack("<BBIH",2,0,0,8192)),b"\x84\0\x20" + data)
    Same("More than that isn't allowed",a.Send(struct.pack("<BBIH",2,0,0,8193)),Error(EINVAL))
    Same("Past its end",a.Send(struct.pack("<BBIH",2,0,9000,10)),b"\x84\0\0")
    Same("Over its end",a.Send(struct.pack("<BBIH",2,0,8190,10)),b"\x84\2\0" + data[-2:])
    Same("A block over its end",a.Send(struct.pack("<BBIH",7,0,8,1000)),b"\x84\xE8\3" + data[8000:] + bytes(808))
    Same("A block put",a.Send(struct.pack("<BBIH",8,0,33,256) + b"\x42" * 256),OK)
    Same("leaves 0s before it",a.Send(struct.pack("<BBIH",2,0,8190,300)),b"\x84\x2C\1" + data[-2:] + bytes(256) + b"\x42" * 42)
    Same("Read on",a.Send(struct.pack("<BBHH",9,0,0,5)),b"\x84\5\0" + data[:5])
    Same("and on",a.Send(struct.pack("<BBHH",9,0,0,5)),b"\x84\5\0" + data[5:10])
    Same("Seek from here",a.Send(struct.pack("<BBiB",11,0,-4,1)),b"\x89\6\0\0\0")
    Same("Seek from the end",a.Send(struct.pack("<BBiB",11,0,-1,2)),b"\x89" + struct.pack("<I",8703))
    Same("Seek before its start",a.Send(struct.pack("<BBiB",11,0,-1,0)),Error(EINVAL))
    Same("Write on",a.Send(struct.pack("<BBHH",10,0,0,3) + b"end"),OK)
    about = a.Send(b"\x0C\0")
    Same("About it",(about[:1],about[15:]),(b"\x86",struct.pack("<HIB",3,8706,0)))
    Same("Made shorter",a.Send(struct.pack("<BBI",13,0,100)),OK)
    Same("and longer",a.Send(struct.pack("<BBI",13,0,110)),OK)
    Same("In use",a.Open("other",0x10,0),Error(EBUSY))
    Same("It can't be deleted yet",a.Send(b"\x10\0\0" + String("dir/new.dat")),Error(EBUSY))
    Same("Closed, with no reply",a.Send(b"\5\0",0),b"")
    Same("It is closed",a.Send(struct.pack("<BBIH",2,0,0,1)),Error(EBADF))
    path = [ os.path.join(r,"NEW.DAT") for r,_,f in os.walk(work) if "NEW.DAT" in f ]
    Check("On the storage, in capitals",len(path) == 1 and open(path[0],"rb").read() == data[:100] + bytes(10))
    Same("There already",a.Open("dir/new.dat",0x31),Error(EEXIST))
    Same("Only to read",a.Open("dir/new.dat")[:2],b"\x83\0")
    Same("so it can't be written",a.Send(struct.pack("<BBIH",3,0,0,1) + b"x"),Error(EBADF))
    a.Send(b"\5\0",0);os.chmod(path[0],0o444)
    Same("A protected file, to write",a.Open("dir/new.dat",1),Error(EACCES))
    Same("and as a protected disk",a.Open("dir/new.dat",2)[:2],b"\x83\0")
    Same("which can't be",a.Send(struct.pack("<BBIH",3,0,0,1) + b"x"),Error(EROFS))
    a.Send(b"\5\0",0);os.chmod(path[0],0o644)
    Same("Emptied",a.Open("dir/new.dat",0x41),b"\x83\0\0\0\0\0")
    a.Send(b"\5\0",0)
    Same("A directory isn't a file",a.Open("dir"),Error(EISDIR))
    Same("nor a file a directory",a.Open("dir/new.dat",8),Error(ENOTDIR))
    Same("Another directory",a.Send(b"\x12" + String("dir/sub")),OK)
    Same("made twice",a.Send(b"\x12" + String("dir/sub")),Error(EEXIST))
    Same("The directory",a.Open("dir",8)[:2],b"\x83\0")
    Same("is listed",a.Send(b"\x0E\0\0"),OK)
    names = {}
    for i in range(2):
        e = a.Send(b"\x0F\0\x40");names[e[22:]] = e[15] & 4
    Same("with both",names,{ b"NEW.DAT":0,b"SUB":4 })
    Same("and no more",a.Send(b"\x0F\0\x40"),OK)
    Same("Only some",a.Send(b"\x0E\0" + String("*.dat")),OK)
    Same("one, cut short",a.Send(b"\x0F\0\3")[21:],b"\3NEW")
    Same("and no more of them",a.Send(b"\x0F\0\3"),OK)
    a.Send(b"\5\0",0)
    Same("It isn't empty",a.Send(b"\x10\1\0" + String("dir")),Error(ENOTEMPTY))
    Same("Another name",a.Send(b"\x11" + String("dir/new.dat") + String("dir/old.dat")),OK)
    Same("Deleted",a.Send(b"\x10\0\0" + String("dir/old.dat")),OK)
    Same("The top one",a.Open("",8)[:2],b"\x83\0")
    Same("Out of the store it can't go",a.Open("../../nabu.cfg") in (Error(EACCES),Error(ENOENT)),True)
    Same("Not a request",a.Send(b"\x77"),Error(ENOTSUP))
    a.Send(b"\xEF",0)
    Same("Goodbye",a.Send(b"\x04"),Error(ESRCH))
    Same("The other goes on",b.Send(b"\x04")[:1],b"\x85")
    Same("until the NABU starts",(nabu.Ask(b"\x83",3),nabu.Ask(b"\x8F\2\2\0\x04\x00",6))[1],b"\4\0" + Error(ESRCH))

# *******************************************************************************************
#
#                                            RetroNET
#
# *******************************************************************************************

def RetroNET(nabu,work,port):
    Same("A directory",nabu.Ask(b"\xEA" + String("d1/d2"),1),b"\1")
    Same("is there",nabu.Ask(b"\xEC" + String("d1/d2"),1),b"\1")
    Same("and another isn't",nabu.Ask(b"\xEC" + String("d3"),1),b"\0")
    Same("One that isn't empty stays",(nabu.Ask(b"\xEB" + String("d1"),1)[1:],nabu.Ask(b"\xEC" + String("d1/d2"),1))[1],b"\1")
    Same("Deleted",(nabu.Ask(b"\xEB" + String("d1/d2"),1),nabu.Ask(b"\xEC" + String("d1/d2"),1)),(b"\1",b"\0"))
    h = nabu.Ask(b"\xA3" + String("t.txt") + b"\1\0\xFF",1)
    nabu.Ask(b"\xA9" + h + b"\x0A\0" + b"0123456789")
    Same("A file's size changed",nabu.Ask(b"\xDF" + h + b"\4\0\0",2),b"\4\0")
    Same("made longer",nabu.Ask(b"\xDF" + h + b"\6\0\0",2),b"\6\0")
    Same("is 0s there",nabu.Ask(b"\xA5" + h + b"\0\0\0\0\x10\0",8),b"\6\x000123\0\0")
    Same("Some cut off",nabu.Ask(b"\xDF" + h + b"\5\0\1",2),b"\1\0")
    Same("More than there is",nabu.Ask(b"\xDF" + h + b"\5\0\1",2),b"\0\0")
    nabu.Ask(b"\xA7" + h)
    Same("With no such file",nabu.Ask(b"\xDF\x09\5\0\0",2),b"\0\0")
    Same("A name's address",nabu.Ask(b"\xED\1" + String("localhost"),10),String("127.0.0.1"))
    Same("A ping",nabu.Ask(b"\xED\0" + String("localhost"),4),struct.pack("<i",-7))
    Check("Room on the disk",0 < struct.unpack("<Q",nabu.Ask(b"\xED\2",8))[0] < 1 << 50)
    Same("No shell",nabu.Ask(b"\xEE\1",1),b"\xFF")

    Same("The server : nobody",nabu.Ask(b"\xD5",1),b"\0")
    one = socket.create_connection(("127.0.0.1",port),5);two = socket.create_connection(("127.0.0.1",port),5)
    time.sleep(0.4)
    Same("Two are there",nabu.Ask(b"\xD5",1),b"\2")
    one.sendall(b"hello");time.sleep(0.2)
    Same("What one sent",(nabu.Ask(b"\xD6",1),nabu.Ask(b"\xD7\3",4),nabu.Ask(b"\xD7\xFF",3)),(b"\5",b"\3hel",b"\2lo"))
    nabu.Ask(b"\xD8" + String("to both"));one.settimeout(5);two.settimeout(5)
    Same("What the NABU sends",(one.recv(99),two.recv(99)),(b"to both",b"to both"))
    one.sendall(bytes(range(256)) * 16);time.sleep(0.3);seen = b""
    while len(seen) < 4096:
        n = nabu.Ask(b"\xD6",1)[0]
        if n == 0: break
        seen += nabu.Ask(b"\xD7" + bytes([ n ]),n + 1)[1:]
    Same("A lot of it",seen,bytes(range(256)) * 16)
    one.close();time.sleep(0.3)
    Same("One has gone",nabu.Ask(b"\xD5",1),b"\1")
    two.close()

class Moved(http.server.BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def do_GET(self):
        if self.path == "/moved": self.send_response(302);self.send_header("Location","/page");self.send_header("Content-Length","0");self.end_headers();return
        self.send_response(200);self.send_header("Content-Length","8");self.end_headers();self.wfile.write(b"the page")

if __name__ == "__main__":
    server = http.server.ThreadingHTTPServer(("127.0.0.1",0),Moved);threading.Thread(target = server.serve_forever,daemon = True).start()
    page = "http://127.0.0.1:{0}/moved".format(server.server_port)
    for quick in (0,1):
        print("Quickly" if quick else "At its real speed")
        with tempfile.TemporaryDirectory() as work:
            with socket.socket() as s: s.bind(("127.0.0.1",0));port = s.getsockname()[1]
            nabu = NABU(work,"-quick",str(quick),"-server",str(port))
            try:
                NHACP(nabu,work)
                RetroNET(nabu,work,port)
                s = Session(nabu,0);s.Send(HELLO)
                Same("A page, that has moved",s.Open(page),b"\x83\0\x08\0\0\0")
                Same("is read",s.Send(struct.pack("<BBIH",2,0,0,99)),b"\x84\x08\0the page")
                s.Send(b"\5\0",0)
                s.Open(page,2)
                Same("and can't be written to",s.Send(struct.pack("<BBIH",3,0,0,1) + b"x"),Error(EROFS))
            finally: nabu.Close()
    print("{0} wrong".format(wrong))
    sys.exit(wrong != 0)
