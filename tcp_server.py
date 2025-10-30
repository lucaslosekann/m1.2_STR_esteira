import socket
import struct
import time
import threading
import sys, termios, tty, select



# Configuração TCP
ADDR = ("0.0.0.0", 6010)
fmt = "<qccq16sqqi"
SIZE = struct.calcsize(fmt)

s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1) 
s.bind(ADDR)
s.listen()
conn, addr = s.accept()
print("Conexão TCP de", addr)

# Função para receber logs
def recv_logs():
    with open('tcp_server.csv', 'w', newline='') as file:
        while True:
            data = recv_all(conn, SIZE)
            if not data:
                print("Conexão encerrada")
                break
            now_us, etype, touch, evt_ts_us, task_name, start_us, end_us, seq = struct.unpack(fmt, data)

            t_pc_us = int(time.time() * 1_000_000) 
            ping = int(round((t_pc_us - now_us)/1000))
            print(f"Ping: {ping} ms")
            file.write(f"{now_us},{etype.decode()},{touch.decode() if touch != b'\x00' else 'N/A'},{evt_ts_us},{task_name.decode().rstrip(chr(0))},{start_us},{end_us},{ping},{seq}\n")

# Função para ler tecla sem bloquear
def getch(timeout=0.1):
    fd = sys.stdin.fileno()
    old = termios.tcgetattr(fd)
    try:
        tty.setcbreak(fd)  # cbreak permite leitura sem Enter, mas ainda processa Ctrl+C
        dr, _, _ = select.select([sys.stdin], [], [], timeout)
        if dr:
            return sys.stdin.read(1)
        return None
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, old)


def send_commands():
    while True:
        c = getch()
        if c and c.lower() == 'e':  # Safety Task
            t_us = int(time.time() * 1_000_000) 
            cmd = bytes([0x55, 0xAA, 0x01]) + struct.pack("<Q", t_us)
            conn.sendall(cmd)
            print(f"Comando enviado: Safety com timestamp {t_us}")
        if c and c.lower() == 's':  # Sort Task
            t_us = int(time.time() * 1_000_000) 
            cmd = bytes([0x55, 0xAA, 0x02]) + struct.pack("<Q", t_us)
            conn.sendall(cmd)
            print(f"Comando enviado: Sort com timestamp {t_us}")

def recv_all(conn, n):
    data = b''
    while len(data) < n:
        packet = conn.recv(n - len(data))
        if not packet:
            return None
        data += packet
    return data

threading.Thread(target=recv_logs, daemon=True).start()
threading.Thread(target=send_commands, daemon=True).start()

while True:
    time.sleep(1)
