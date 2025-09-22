import pandas as pd
import glob
import numpy as np
import matplotlib.pyplot as plt
import seaborn as sns

# Deadlines em us
DEADLINES = {
    'ENC_SENSE': 5000,
    'SPD_CTRL': 10000,
    'SORT_ACT': 10000,
    'SAFETY': 5000,
    'INJECT_LOAD': 0
}

files = glob.glob('logs/logs_case_*.txt')

all_data = []
for file in files:
    df = pd.read_csv(file, header=None, names=['now_us','scenario','etype','touch','evt_ts_us','task_name','start_us','end_us'])
    df['file'] = file
    all_data.append(df)

logs = pd.concat(all_data, ignore_index=True)

for col in ['now_us','evt_ts_us','start_us','end_us']:
    logs[col] = pd.to_numeric(logs[col], errors='coerce').fillna(0).astype('int64')

logs['exec_time_us'] = logs['end_us'] - logs['start_us']

logs['latency_us'] = np.where(np.logical_and(logs['evt_ts_us'] > 0, logs['start_us']>0), logs['start_us'] - logs['evt_ts_us'], np.nan)

def check_miss(row):
    dl = DEADLINES.get(row['task_name'], 0)
    if dl == 0: 
        return False
    return row['exec_time_us'] > dl

logs['miss'] = logs.apply(check_miss, axis=1)

stats = logs.groupby(['scenario','task_name']).agg(
    count=('task_name','count'),
    avg_exec_time_us=('exec_time_us','mean'),
    max_exec_time_us=('exec_time_us','max'),
    avg_latency_us=('latency_us','mean'),
    max_latency_us=('latency_us','max'),
    misses=('miss','sum')
).reset_index()

stats.to_csv('log_analysis_summary.csv', index=False)

tasks = logs['task_name'].unique()

sns.set(style="whitegrid", palette="Set2")

for task in tasks:
    if task == 'NONE':
        continue

    task_data = logs[logs['task_name'] == task]
    
    if task == 'SAFETY' or task == 'SORT_ACT':
        plt.figure(figsize=(10,6))
        sns.boxplot(x='scenario', y='latency_us', data=task_data)
        plt.xticks(rotation=45)
        plt.title(f'Latência da tarefa {task} por cenário')
        plt.ylabel('Latência (µs)')
        plt.xlabel('Cenário')
        plt.tight_layout()
        plt.savefig(f'latency_{task}.png')
        plt.show()
    
    plt.figure(figsize=(10,6))
    sns.boxplot(x='scenario', y='exec_time_us', data=task_data)
    plt.xticks(rotation=45)
    plt.title(f'Tempo de execução da tarefa {task} por cenário')
    plt.ylabel('Tempo de execução (µs)')
    plt.xlabel('Cenário')
    plt.tight_layout()
    plt.savefig(f'exec_time_{task}.png')
    plt.show()


print(stats)
