# Makes the charts and the table data for the report from results.csv
import csv, json
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch
rows=list(csv.DictReader(open('results.csv')))
for r in rows:
    for k,v in r.items():
        if k not in('test','variant','system','outage'):
            try:r[k]=float(v)
            except:pass
A={(r['system'],int(r['N'])):r for r in rows if r['test']=='A_load'}
B={(r['system'],round(r['loss']*100)):r for r in rows if r['test']=='B_loss'}
C={r['system']:r for r in rows if r['test']=='C_outage'}
D=[r for r in rows if r['test']=='D_ablation']
Ns=[20,50,100,150,200]; L=[5,15,30]
BLUE="#1F4E79";RED="#c0392b"
fig,ax=plt.subplots(1,3,figsize=(11,3.4))
ax[0].plot(Ns,[A[('before',n)]['broker_msg_s'] for n in Ns],'o-',color=RED,label="Before");ax[0].plot(Ns,[A[('after',n)]['broker_msg_s'] for n in Ns],'o-',color=BLUE,label="After")
ax[0].axhline(250,color="gray",ls="--",lw=1);ax[0].text(22,205,"broker capacity 250 msg/s",fontsize=7);ax[0].set_title("Broker load (messages/s)",fontsize=9)
ax[1].plot(Ns,[A[('before',n)]['resp_mean_ms'] for n in Ns],'o-',color=RED,label="Before");ax[1].plot(Ns,[A[('after',n)]['resp_mean_ms'] for n in Ns],'o-',color=BLUE,label="After")
ax[1].set_yscale('log');ax[1].set_title("Alarm response time, mean (ms, log scale)",fontsize=9)
ax[2].plot(Ns,[A[('before',n)]['traffic_kbps'] for n in Ns],'o-',color=RED,label="Before");ax[2].plot(Ns,[A[('after',n)]['traffic_kbps'] for n in Ns],'o-',color=BLUE,label="After")
ax[2].set_title("Traffic at the broker (kbps)",fontsize=9)
for a in ax: a.set_xlabel("Number of machine nodes");a.grid(alpha=.3)
ax[0].legend(fontsize=7,loc="center left")
plt.tight_layout();plt.savefig("c_load.png",dpi=160);plt.close()
fig,ax=plt.subplots(1,2,figsize=(9,3.2))
x=range(3)
ax[0].bar([i-0.2 for i in x],[B[('before',l)]['resp_mean_ms'] for l in L],0.4,color=RED,label="Before");ax[0].bar([i+0.2 for i in x],[B[('after',l)]['resp_mean_ms'] for l in L],0.4,color=BLUE,label="After")
ax[0].set_xticks(list(x));ax[0].set_xticklabels([f"{l}% loss" for l in L]);ax[0].set_title("Alarm response, mean (ms), N=100",fontsize=9);ax[0].legend(fontsize=7)
ax[1].bar([-0.2,0.8],[C['before']['resp_mean_ms'],C['before']['resp_max_ms']],0.4,color=RED,label="Before");ax[1].bar([0.2,1.2],[C['after']['resp_mean_ms'],C['after']['resp_max_ms']],0.4,color=BLUE,label="After")
ax[1].set_xticks([0,1]);ax[1].set_xticklabels(["mean","worst case"]);ax[1].set_title("Alarm response during 10 s broker outage (ms)",fontsize=9);ax[1].legend(fontsize=7)
plt.tight_layout();plt.savefig("c_robust.png",dpi=160);plt.close()
short=["Before","Full\nafter","no RBE","no batching","fixed\nretry"]
cols=[RED,BLUE,"#7f8c8d","#7f8c8d","#7f8c8d"]
fig,ax=plt.subplots(1,3,figsize=(11,3.2))
for a,key,t in zip(ax,['traffic_kbps','resp_mean_ms','node_tx'],["Traffic at broker (kbps)","Alarm response, mean (ms)","Transmissions per node (150 s)"]):
    a.bar(short,[d[key] for d in D],color=cols);a.set_title(t,fontsize=9);a.tick_params(axis='x',labelsize=7)
    for i,d in enumerate(D): a.text(i,d[key]*1.01,f"{d[key]:.0f}",ha="center",fontsize=7)
plt.tight_layout();plt.savefig("c_ablation.png",dpi=160);plt.close()
def box(ax,x,y,w,h,t,c,fs=8):
    ax.add_patch(FancyBboxPatch((x,y),w,h,boxstyle="round,pad=0.02",fc=c,ec="#333",lw=1.1));ax.text(x+w/2,y+h/2,t,ha="center",va="center",fontsize=fs)
def arr(ax,x1,y1,x2,y2,t="",dy=0.18):
    ax.annotate("",xy=(x2,y2),xytext=(x1,y1),arrowprops=dict(arrowstyle="->",lw=1.2))
    if t: ax.text((x1+x2)/2,(y1+y2)/2+dy,t,fontsize=7,color="#a00",ha="center")
fig,axs=plt.subplots(2,1,figsize=(9.5,6.6))
ax=axs[0];ax.set_xlim(0,14);ax.set_ylim(0,3.6);ax.axis("off")
box(ax,0.1,1.3,2.0,1.0,"Machine node\n(every reading,\nevery 2 s)","#cfe8ff")
box(ax,3.4,1.3,2.0,1.0,"MQTT broker\n(1 device)","#ffe9b3")
box(ax,6.7,2.4,2.0,0.9,"Edge unit","#d8f5d0")
box(ax,10.0,1.3,2.0,1.0,"Actuator\n(fan)","#ffe0b3")
arr(ax,2.1,1.8,3.4,1.8,"data");arr(ax,5.4,2.1,6.7,2.8,"");arr(ax,6.7,2.6,5.4,2.2,"");arr(ax,5.4,1.6,10.0,1.6,"command");arr(ax,10.0,1.2,5.4,1.2,"status",dy=-0.4);arr(ax,3.4,1.0,2.1,1.0,"status",dy=-0.4)
ax.set_title("BEFORE: every reading uses the broker three times (data, command, status)",fontsize=10)
ax=axs[1];ax.set_xlim(0,14);ax.set_ylim(0,3.6);ax.axis("off")
box(ax,0.1,1.3,2.0,1.0,"Machine node\n(sends only on\nchange)","#cfe8ff")
box(ax,3.4,1.3,2.4,1.0,"Area gateway\n(edge control,\n1 s batching)","#d8f5d0")
box(ax,7.2,2.3,2.2,0.9,"MQTT broker\n(telemetry only)","#ffe9b3")
box(ax,10.4,1.3,2.0,1.0,"Actuator\n(fan)","#ffe0b3")
arr(ax,2.1,1.8,3.4,1.8,"retry with\nback-off",dy=0.2);arr(ax,5.8,2.2,7.2,2.7,"batch every 1 s");arr(ax,5.8,1.8,10.4,1.8,"local fan command",dy=0.2)
ax.set_title("AFTER: the fan is controlled locally; the broker only receives batched telemetry",fontsize=10)
plt.tight_layout();plt.savefig("c_arch.png",dpi=160);plt.close()
def f(v,d=0): return f"{v:,.{d}f}"
t1=[[str(n),f"{f(A[('before',n)]['broker_msg_s'],0)} → {f(A[('after',n)]['broker_msg_s'],1)}",f"{f(A[('before',n)]['broker_util'],0)} % → {f(A[('after',n)]['broker_util'],1)} %",f"{f(A[('before',n)]['drops_pct'],1)} % → {f(A[('after',n)]['drops_pct'],1)} %",f"{f(A[('before',n)]['traffic_kbps'],0)} → {f(A[('after',n)]['traffic_kbps'],1)}"] for n in Ns]
t2=[[str(n),f"{f(A[('before',n)]['resp_mean_ms'])} → {f(A[('after',n)]['resp_mean_ms'])}",f"{f(A[('before',n)]['resp_p95_ms'])} → {f(A[('after',n)]['resp_p95_ms'])}",f"{f(A[('before',n)]['tele_mean_ms'])} → {f(A[('after',n)]['tele_mean_ms'])}",f"{f(A[('before',n)]['delivery_pct'],1)} → {f(A[('after',n)]['delivery_pct'],1)}"] for n in Ns]
t3=[[f"{l} %",f"{f(B[('before',l)]['resp_mean_ms'])} → {f(B[('after',l)]['resp_mean_ms'])}",f"{f(B[('before',l)]['resp_p95_ms'])} → {f(B[('after',l)]['resp_p95_ms'])}",f"{f(B[('before',l)]['delivery_pct'],1)} → {f(B[('after',l)]['delivery_pct'],1)}"] for l in L]
t4=[["Alarm response, mean (ms)",f(C['before']['resp_mean_ms']),f(C['after']['resp_mean_ms'])],["Alarm response, worst case (ms)",f(C['before']['resp_max_ms']),f(C['after']['resp_max_ms'])],["Readings stored at the server (%)",f(C['before']['delivery_pct'],1),f(C['after']['delivery_pct'],1)],["Alarms missed",f"{C['before']['missed']:.0f} of {C['before']['events']:.0f}",f"{C['after']['missed']:.0f} of {C['after']['events']:.0f}"]]
t5=[[d['variant'],f(d['broker_msg_s'],1),f(d['traffic_kbps'],1),f(d['resp_mean_ms']),f(d['resp_p95_ms']),f(d['node_tx'])] for d in D]
b,a=A[('before',100)],A[('after',100)]
def chg(x,y): return f"{(y-x)/x*100:+.0f} %"
keys=[("Broker load (msg/s)",'broker_msg_s',1),("Broker utilization (%)",'broker_util',1),("Traffic at broker (kbps)",'traffic_kbps',1),("Alarm response, mean (ms)",'resp_mean_ms',0),("Alarm response, 95th percentile (ms)",'resp_p95_ms',0),("Telemetry latency, mean (ms)",'tele_mean_ms',0),("Transmissions per node (150 s)",'node_tx',0),("Average node current (mA)",'node_ma',1),("Battery life, 2000 mAh (hours)",'battery_h',1)]
t6=[[n,f(b[k],d),f(a[k],d),chg(b[k],a[k])] for n,k,d in keys]
json.dump(dict(t1=t1,t2=t2,t3=t3,t4=t4,t5=t5,t6=t6),open('tables.json','w'),indent=1)
print("charts and tables written")
