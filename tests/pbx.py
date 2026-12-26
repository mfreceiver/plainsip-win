"""Loopback-only SIP smoke peer. Run before smoke.exe."""
import re
import socket
import time
import struct
import threading


def audio(port):
    for i in range(85):
        pcmu = bytes([0x91, 0x91, 0x11, 0x11]) * 40
        header = struct.pack("!BBHII", 128, 0, i, i * 160, 42)
        rtp.sendto(header + pcmu, ("127.0.0.1", port))
        time.sleep(0.02)


def check_incoming(address):
    dest = f"sip:1001@127.0.0.1:{address[1]}"
    lines = [f"INVITE {dest} SIP/2.0",
             "Via: SIP/2.0/UDP 127.0.0.1:15070;branch=z9hG4bK-incoming",
             "From: <sip:other@127.0.0.1>;tag=inbound",
             f"To: <{dest}>", "Call-ID: inbound@localhost", "CSeq: 1 INVITE",
             "Max-Forwards: 70", "Contact: <sip:other@127.0.0.1:15070>",
             "Content-Length: 0", "", ""]
    sip.sendto("\r\n".join(lines).encode(), address)
    reply = sip.recv(65535).decode()
    while reply.startswith("SIP/2.0 1"):
        reply = sip.recv(65535).decode()
    assert reply.startswith("SIP/2.0 486"), reply.splitlines()[0]
    lines[0] = f"ACK {dest} SIP/2.0"
    lines[3] = next(line for line in reply.splitlines() if line.startswith("To:"))
    lines[5] = "CSeq: 1 ACK"
    sip.sendto("\r\n".join(lines).encode(), address)
    print("incoming 486 OK", flush=True)


sip = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sip.bind(("127.0.0.1", 15070))
sip.settimeout(20)
rtp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
rtp.bind(("127.0.0.1", 15072))
rtp.settimeout(1)
methods = []
while True:
    data, address = sip.recvfrom(65535)
    request = data.decode()
    method = request.split()[0]
    methods.append(method)
    print(request.splitlines()[0], flush=True)
    if method == "ACK":
        continue
    headers = [line for line in request.split("\r\n") if line.lower().startswith(
        ("via:", "from:", "to:", "call-id:", "cseq:", "contact:"))]
    headers = [line + ";tag=peer" if line.lower().startswith("to:") and ";tag=" not in line else line for line in headers]
    if method == "REGISTER" and "Authorization: Digest" not in request:
        challenge = ["SIP/2.0 401 Unauthorized", *headers,
                     'WWW-Authenticate: Digest realm="local", nonce="test-nonce", algorithm=MD5',
                     "Content-Length: 0", "", ""]
        sip.sendto("\r\n".join(challenge).encode(), address)
        continue
    body = ""
    if method == "INVITE":
        assert re.match(r"INVITE sip:\*8(?:%23|#)@", request)
        assert "m=video" not in request and "a=candidate" not in request
        headers = [line for line in headers if not line.lower().startswith("contact:")]
        headers += ["Contact: <sip:peer@127.0.0.1:15070>", "Content-Type: application/sdp"]
        payload = re.search(r"a=rtpmap:(\d+) telephone-event/8000", request).group(1)
        body = ("v=0\r\no=peer 1 1 IN IP4 127.0.0.1\r\ns=test\r\nc=IN IP4 127.0.0.1\r\nt=0 0\r\n"
                f"m=audio 15072 RTP/AVP 0 {payload}\r\na=rtpmap:0 PCMU/8000\r\n"
                f"a=rtpmap:{payload} telephone-event/8000\r\na=fmtp:{payload} 0-16\r\n")
    response = "\r\n".join(["SIP/2.0 200 OK", *headers, f"Content-Length: {len(body)}", "", body])
    sip.sendto(response.encode(), address)
    if method == "REGISTER":
        check_incoming(address)
    if method == "INVITE":
        port = int(re.search(r"m=audio (\d+)", request).group(1))
        threading.Thread(target=audio, args=(port,)).start()
    if method == "BYE":
        assert methods[:4] == ["REGISTER", "REGISTER", "INVITE", "ACK"]
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            packet = rtp.recv(2048)
            if packet[1] & 127 == int(payload) and packet[12] == 5:
                print("DTMF 5 OK")
                break
        else:
            raise AssertionError("No DTMF")
        break
