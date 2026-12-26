"""Loopback-only SIP smoke peer. Run before smoke.exe."""
import re
import select
import socket
import struct
import threading
import time

sip = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sip.bind(("127.0.0.1", 15070))
control = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
control.bind(("127.0.0.1", 15071))
rtp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
rtp.bind(("127.0.0.1", 15072))
rtp.settimeout(1)
methods = []
calls = {}
client = None
address = None
payload = None
seen = set()
finished = set()


def audio(port):
    for i in range(85):
        pcmu = bytes([0x91, 0x91, 0x11, 0x11]) * 40
        header = struct.pack("!BBHII", 128, 0, i, i * 160, 42)
        rtp.sendto(header + pcmu, ("127.0.0.1", port))
        time.sleep(0.02)


def notify(message):
    control.sendto(message.encode(), client)


def header(message, name):
    return next(line for line in message.split("\r\n") if line.lower().startswith(name.lower() + ":"))


callers = {"reject": "2001", "cancel": "2002", "answer": "2003", "busy": "2004",
           "replace": "2005", "early": "2006", "short": "2007", "waiting": "2008", "closing": "2009"}


def incoming(name):
    dest = f"sip:1001@127.0.0.1:{address[1]}"
    body = ("v=0\r\no=peer 1 1 IN IP4 127.0.0.1\r\ns=test\r\nc=IN IP4 127.0.0.1\r\nt=0 0\r\n"
            "m=audio 15072 RTP/AVP 0\r\na=rtpmap:0 PCMU/8000\r\n")
    caller = callers[name]
    lines = [f"INVITE {dest} SIP/2.0",
             f"Via: SIP/2.0/UDP 127.0.0.1:15070;branch=z9hG4bK-{name}",
             f"From: <sip:{caller}@127.0.0.1>;tag={name}", f"To: <{dest}>",
             f"Call-ID: {name}@localhost", "CSeq: 1 INVITE", "Max-Forwards: 70",
             "Contact: <sip:peer@127.0.0.1:15070>", "Content-Type: application/sdp",
             f"Content-Length: {len(body)}", "", body]
    if name == "replace":
        tag = re.search(r";tag=([^;\s]+)", header(calls["answer-response"], "To")).group(1)
        lines.insert(8, f"Replaces: answer@localhost;to-tag={tag};from-tag=answer")
    if name == "closing":
        bye = calls["pending-bye"]
        tag = re.search(r";tag=([^;\s]+)", header(bye, "From")).group(1)
        dialog = header(bye, "Call-ID").split(":", 1)[1].strip()
        lines.insert(8, f"Replaces: {dialog};to-tag={tag};from-tag=peer")
    calls[name] = lines
    sip.sendto("\r\n".join(lines).encode(), address)


def request(name, method, response=None):
    lines = calls[name][:]
    lines[0] = lines[0].replace("INVITE", method, 1)
    lines[5] = f"CSeq: {2 if method == 'BYE' else 1} {method}"
    if response:
        lines[3] = header(response, "To")
    if method == "BYE" or (method == "ACK" and response.startswith("SIP/2.0 200")):
        lines[1] = f"Via: SIP/2.0/UDP 127.0.0.1:15070;branch=z9hG4bK-{name}-{method}"
    lines = [line for line in lines[:8] if not line.startswith("Content-Type:")]
    lines += ["Content-Length: 0", "", ""]
    sip.sendto("\r\n".join(lines).encode(), address)


deadline = time.monotonic() + 90
while time.monotonic() < deadline:
    ready, _, _ = select.select([sip, control], [], [], 1)
    for sock in ready:
        data, peer = sock.recvfrom(65535)
        message = data.decode()
        if sock is control:
            client = peer
            if message in callers:
                incoming(message)
            elif message == "end-short":
                request("short", "ACK", calls["short-response"])
                request("short", "BYE", calls["short-response"])
            elif message == "send-cancel":
                request("cancel", "CANCEL")
            elif message == "bye":
                request("answer", "BYE", calls["answer-response"])
            continue
        print(message.splitlines()[0], flush=True)
        if message.startswith("SIP/2.0"):
            name = header(message, "Call-ID").split(":", 1)[1].strip().split("@")[0]
            code = int(message.split()[1])
            cseq = header(message, "CSeq").split()[-1]
            if name not in calls:
                continue
            if code == 100 and name == "early" and name not in seen:
                seen.add(name)
                request(name, "CANCEL")
            if code == 180 and cseq == "INVITE" and name not in seen:
                seen.add(name)
                notify(name + ":180")
            if code >= 200 and cseq == "INVITE":
                expected = {"cancel": 487, "early": 487, "answer": 200, "short": 200}.get(name, 486)
                assert code == expected, (name, code)
                if name not in ("busy", "waiting", "replace"):
                    assert name in seen, (name, "missing 180")
                if name == "short":
                    calls["short-response"] = message
                else:
                    request(name, "ACK", message)
                if name == "answer" and name not in finished:
                    calls["answer-response"] = message
                    port = int(re.search(r"m=audio (\d+)", message).group(1))
                    threading.Thread(target=audio, args=(port,), daemon=True).start()
                if name not in finished:
                    finished.add(name)
                    notify(name + ":" + str(code))
            elif cseq == "BYE" and code == 200:
                notify(name + ":bye")
            continue
        address = peer
        method = message.split()[0]
        methods.append(method)
        if method == "ACK":
            continue
        headers = [line for line in message.split("\r\n") if line.lower().startswith(
            ("via:", "from:", "to:", "call-id:", "cseq:", "contact:"))]
        headers = [line + ";tag=peer" if line.lower().startswith("to:") and ";tag=" not in line else line for line in headers]
        if method == "REGISTER" and "Authorization: Digest" not in message:
            response = ["SIP/2.0 401 Unauthorized", *headers,
                        'WWW-Authenticate: Digest realm="local", nonce="test-nonce", algorithm=MD5',
                        "Content-Length: 0", "", ""]
            sip.sendto("\r\n".join(response).encode(), address)
            continue
        body = ""
        if method == "INVITE":
            assert re.match(r"INVITE sip:\*8(?:%23|#)@", message)
            assert "m=video" not in message and "a=candidate" not in message
            headers = [line for line in headers if not line.lower().startswith("contact:")]
            headers += ["Contact: <sip:peer@127.0.0.1:15070>", "Content-Type: application/sdp"]
            payload = re.search(r"a=rtpmap:(\d+) telephone-event/8000", message).group(1)
            body = ("v=0\r\no=peer 1 1 IN IP4 127.0.0.1\r\ns=test\r\nc=IN IP4 127.0.0.1\r\nt=0 0\r\n"
                    f"m=audio 15072 RTP/AVP 0 {payload}\r\na=rtpmap:0 PCMU/8000\r\n"
                    f"a=rtpmap:{payload} telephone-event/8000\r\na=fmtp:{payload} 0-16\r\n")
        response = "\r\n".join(["SIP/2.0 200 OK", *headers, f"Content-Length: {len(body)}", "", body])
        if method == "BYE":
            # Keep the original dialog hanging up until the replacement is rejected.
            calls["pending-bye"] = message
            incoming("closing")
            sip.settimeout(3)
            while True:
                reply = sip.recv(65535).decode()
                if reply.startswith("SIP/2.0") and header(reply, "Call-ID").endswith("closing@localhost"):
                    assert reply.startswith("SIP/2.0 486"), reply
                    request("closing", "ACK", reply)
                    print("Replaces during BYE rejected", flush=True)
                    break
        sip.sendto(response.encode(), address)
        if method == "INVITE":
            port = int(re.search(r"m=audio (\d+)", message).group(1))
            threading.Thread(target=audio, args=(port,), daemon=True).start()
        if method == "BYE":
            assert methods[:4] == ["REGISTER", "REGISTER", "INVITE", "ACK"], methods
            end = time.monotonic() + 2
            while time.monotonic() < end:
                try:
                    packet = rtp.recv(2048)
                except socket.timeout:
                    continue
                if packet[1] & 127 == int(payload) and packet[12] == 5:
                    print("DTMF 5 OK", flush=True)
                    raise SystemExit(0)
            raise AssertionError("No DTMF")
raise AssertionError("PBX timed out")
