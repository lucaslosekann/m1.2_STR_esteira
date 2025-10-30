import socket, struct, time, threading, sys, termios, tty, select

fmt = "<qccq16sqqi"
SIZE = struct.calcsize(fmt)
ADDR = ("0.0.0.0", 6010)

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(ADDR)
print("Aguardando UDP em", ADDR)

last_src = None 


def recv_logs():
    global last_src
    with open('udp_server.csv', 'w', newline='') as file:
        while True:
            data, src = s.recvfrom(SIZE)
            last_src = src 
            now_us, etype, touch, evt_ts_us, task_name, start_us, end_us, seq = struct.unpack(fmt, data)
            t_pc_us = int(time.time() * 1_000_000)
            ping = int(round((t_pc_us - now_us)/1000))
            print(f"Ping: {ping} ms")
            file.write(f"{now_us},{etype.decode()},{touch.decode() if touch != b'\x00' else 'N/A'},{evt_ts_us},{task_name.decode().rstrip(chr(0))},{start_us},{end_us},{ping},{seq}\n")

def getch(timeout=0.1):
    fd = sys.stdin.fileno()
    old = termios.tcgetattr(fd)
    try:
        tty.setcbreak(fd) 
        dr, _, _ = select.select([sys.stdin], [], [], timeout)
        if dr:
            return sys.stdin.read(1)
        return None
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, old)

def send_commands():
    global last_src
    while True:
        if last_src is None:
            time.sleep(0.1)
            continue
        c = getch()
        if not c:
            continue

        t_us = int(time.time() * 1_000_000)
        if c.lower() == 'e':  # Safety Task
            cmd = bytes([0x55, 0xAA, 0x01]) + struct.pack("<Q", t_us)
            s.sendto(cmd, last_src)
            print(f"Comando enviado: Safety com timestamp {t_us}")
        if c.lower() == 's':  # Sort Task
            cmd = bytes([0x55, 0xAA, 0x02]) + struct.pack("<Q", t_us)
            s.sendto(cmd, last_src)
            print(f"Comando enviado: Sort com timestamp {t_us}")

# Threads para receber logs e enviar comandos
threading.Thread(target=recv_logs, daemon=True).start()
threading.Thread(target=send_commands, daemon=True).start()

while True:
    time.sleep(1)
