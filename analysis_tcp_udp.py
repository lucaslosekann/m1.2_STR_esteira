import pandas as pd
import matplotlib.pyplot as plt
import numpy as np

header = ['now_us','etype','touch','evt_ts_us','task_name','start_us','end_us','ping','seq']
TCP_FILE = "tcp_server_worst.csv"
UDP_FILE = "udp_server_worst.csv"

#define PRIO_ENC 5
#define PRIO_CTRL 4
#define PRIO_SORT 4
#define PRIO_ESTOP 5
TASK_INFO = {
    "ENC_SENSE": {"priority": 5, "deadline_us": 5_000},
    "SPD_CTRL": {"priority": 4, "deadline_us": 10_000},
    "SORT_ACT": {"priority": 4, "deadline_us": 10_000},
    "SAFETY": {"priority": 5, "deadline_us": 5_000},
    "INJECT_LOAD": {"priority": 0, "deadline_us": 1_000_000},
    "TIME_TASK": {"priority": 1, "deadline_us": 1_000_000},
}

# Parâmetros do modelo (m,k)-firm
K = 10
M = 9



def load_data():
    tcp = pd.read_csv(TCP_FILE, header=None, names=header)
    udp = pd.read_csv(UDP_FILE, header=None, names=header)

    tcp["protocol"] = "TCP"
    udp["protocol"] = "UDP"

    df = pd.concat([tcp, udp], ignore_index=True)
    df.sort_values(["protocol", "seq"], inplace=True)
    df.reset_index(drop=True, inplace=True)
    return df


def enrich_data(df):
    df["response_time_us"] = np.where(
        df["evt_ts_us"] != 0,
        df["end_us"] - df["evt_ts_us"],
        df["end_us"] - df["start_us"]
    )
    df["exec_time_us"] = df["end_us"] - df["start_us"]

    df["priority"] = df["task_name"].map(lambda x: TASK_INFO.get(x, {}).get("priority"))
    df["deadline_us"] = df["task_name"].map(lambda x: TASK_INFO.get(x, {}).get("deadline_us"))
    df["miss"] = df["response_time_us"] > df["deadline_us"]

    return df


def compute_wcrt(df):
    print("\n===== WCRT por tarefa =====")
    for task, group in df.groupby("task_name"):
        wcrt_100 = group["response_time_us"].max()
        wcrt_99 = group["response_time_us"].quantile(0.99)
        print(f"{task:<15} HWM(100%)={wcrt_100:.0f} us | HWM(99%)={wcrt_99:.0f} us")


def compute_firm(df):
    print(f"\n===== (m,k)-firm: ({M},{K}) =====")
    for task, group in df.groupby("task_name"):
        group = group.sort_values("seq")
        misses = group["miss"].rolling(K).sum()
        firm_ok = (misses <= (K - M)).mean() * 100
        print(f"{task:<15} Cumprimento: {firm_ok:.1f}% das janelas")


def compare_tcp_udp():
    tcp = pd.read_csv(TCP_FILE, header=None, names=header)
    udp = pd.read_csv(UDP_FILE, header=None, names=header)

    merged = tcp.merge(udp, on="seq", suffixes=("_tcp", "_udp"))
    merged["delta_ping_ms"] = merged["ping_tcp"] - merged["ping_udp"]

    print("\n===== Comparação TCP vs UDP =====")
    print(f"Média ping TCP: {merged['ping_tcp'].mean():.2f} ms")
    print(f"Média ping UDP: {merged['ping_udp'].mean():.2f} ms")
    print(f"Média diferença: {merged['delta_ping_ms'].mean():.2f} ms")

    # Gráfico opcional
    plt.figure()
    plt.plot(merged["seq"], merged["ping_tcp"], label="TCP")
    plt.plot(merged["seq"], merged["ping_udp"], label="UDP")
    plt.title("Ping TCP vs UDP")
    plt.xlabel("Seq")
    plt.ylabel("Ping (ms)")
    plt.legend()
    plt.grid()
    plt.tight_layout()
    plt.savefig("ping_comparison.png")





def main():
    df = load_data()
    df = enrich_data(df)

    compute_wcrt(df)
    compute_firm(df)
    compare_tcp_udp()

    df.to_csv("analyzed_log.csv", index=False)


if __name__ == "__main__":
    main()