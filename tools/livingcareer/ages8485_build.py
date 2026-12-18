import pickle,struct,random,collections,json,re,glob
G,out,NAT=pickle.load(open('m.pkl','rb'))
H='''LUC NILIS 17|MARC WILMOTS 16|PHILIPPE ALBERT 17|FLEMMING POVLSEN 17|BRIAN LAUDRUP 16|MATTHIAS SAMMER 16|TONY ADAMS 17|PAUL MERSON 16|GARY STEVENS 22|PAUL GASCOIGNE 17|TIM FLOWERS 17|ALAIN ROCHE 16|BASILE BOLI 17|DIDIER DESCHAMPS 16|ULRICH STEIN 29|STEFAN REUTER 17|AARON WINTER 17|ED DE GOEY 17|WIM JONK 17|PAOLO MALDINI 16|RUGGIERO RIZZITELLI 16|PIERLUIGI CASIRAGHI 16|NICOLA BERTI 17|JACKI DZIEKANOWSKI 21|STEVE STAUNTON 16|GHEORGHE POPESCU 16|DORINEL MUNTEANU 16|IOAN SABAU 16|STANISLAV CHERCHESOV 21|IAIN DURRANT 17|DEREK FERGUSON 17|JOHN COLLINS 16|MARTIN VAZQUEZ 18|ELOY 20|RAFAEL ALKORTA 16|KUBILAY TURKYILMAZ 17|VLADIMIR JUGOVIC 16|IGOR STIMAC 16|DAVOR SUKER 16|SRECKO KATANEC 21|DEJAN SAVICEVIC 17|HARALD SCHUMACHER 30|ULRICH STIELIKE 29|ZICO 31|DANI 33|FALCAO 30|MIGUEL ANGEL 36|VASILIS CHATZIPANAGIS 29|EDER 27|JOHN BARNES 20|KLAUS FICHTEL 39|LEANDRO 25|PIETRO FANNA 26|AGUSTIN GAJATE 26|DIAMANTINO 25|GIUSEPPE FURINO 38|JULIO CESAR ROMERO 24|MARCOS ALONSO 24|SERGIY BALTACHA 26|ANDY GRAY 28|BATISTA 29|FEDOR CHERENKOV 25|GENNADY LITOVCHENKO 20|GERARDO 27|J. BERTRAND-DEMANES 32|JAVIER AGUIRRE 25|JOSE TOURE 23|MANUEL SANCHIS 19|QUIQUE RAMOS 28|STEFAN ENGELS 23|STEPHEN LYNEX 26|URRUTI 32|BRANKO OBLAK 37|GABI BALINT 21|ISMAEL URTUBI 23|MANUEL NEGRETE 25|OCEANO 22|PAT BONNER 24|PAULO FUTRE 18|POLI RINCON 27|RUBEN CANO 33|SERGEY BOROVSKI 28|ALEXEI MIKHAILICHENKO 21|ANDRE 26|ANDREI ZYGMANTOVIC 21|AVI COHEN 27|GEORGIY KONDRATJEV 24|JOHN BUMSTEAD 25|KENNETH BRYLLE 25|JOHN ROBERTSON 31'''
HAND={a.rsplit(' ',1)[0]:int(a.rsplit(' ',1)[1]) for a in H.split('|')}
skip=set()
STAR={}
for s in (open('stars.txt').read().strip()+'').split('|'):
    n,p=s.rsplit(' ',1)
    p=int(p); p=p-4 if p<=41 else p-3 if p<=42 else p-1 if p<=44 else p   # (the 1984 world starts with more good men than 1996's)
    if n not in skip: STAR[n]=p
band=lambda p:0 if p<6 else 1 if p<12 else 2 if p<18 else 3 if p<25 else 4
emp=collections.defaultdict(list)
ages={}
for k,g in G.items():
    if k[0] in HAND and g['price']>=11: ages[k]=HAND[k[0]]
    elif k in out:
        a,_,h=out[k]
        if a<=17 and g['price']>=12 and h!='exact': continue
        ages[k]=a; emp[k[2],band(g['price'])].append(a)
known=len(ages)
for k,v in sorted(emp.items()): print(k,len(v),'mean %.1f'%(sum(v)/len(v)),'<=20: %d%%'%(100*sum(x<=20 for x in v)/len(v)),'33+: %d%%'%(100*sum(x>=33 for x in v)/len(v)))
for k,g in G.items():
    if k not in ages:
        r=random.Random('%s/%d'%(k[0],k[1])); ages[k]=min(37,r.choice(sorted(emp[k[2],band(g['price'])])))
def fnv(b,h=2166136261):
    for c in b: h=((h^c)*16777619)&0xffffffff
    return h
src=open('/home/claude/cplus/o/src/living_career.c').read(); print(re.search(r'static uint32_t fnv\([^}]*}',src).group(0))
rows={};ns=0
TOP={}
for k,g in G.items(): TOP[k[0]]=max(TOP.get(k[0],0),g['price'])
for k,g in G.items():
    n,nat,gk=k; pot=STAR.get(n,0) if ages[k]<=26 else 0
    if n=='MARCOS' and not gk: pot=0
    if n=='RONALDO' and gk: pot=0
    if n=='CLAUDIO LOPEZ' and nat!=68 : pass
    for pos,price in g['rec']:
        q=pot if price>=max(x[1] for x in g['rec'])-8 and price>=TOP.get(n,0)-8 else 0
        b=n.encode('latin1','replace')[:22]
        h=fnv(bytes([0,nat&255,pos&255,price&255]),fnv(b)); 
        if q: ns+=1
        rows[h]=(ages[k],max(q,price) if q else 0)
open('ages8485.bin','wb').write(b'LCA2'+struct.pack('<I',len(rows))+b''.join(struct.pack('<IBB',h,a,p) for h,(a,p) in sorted(rows.items())))
print('people',len(G),'known',known,'rows',len(rows),'with potential',ns)
for n in('IAN RUSH','PAUL GASCOIGNE','DIEGO MARADONA','PAOLO MALDINI','MARCO VAN BASTEN','MICHEL PLATINI','KENNY DALGLISH','JOHN COLLINS','JOHN ROBERTSON','PETER SCHMEICHEL','GHEORGHE HAGI','ALAN SMITH','GARY STEVENS','MANOLO','MICHEL','PAUL MCSTAY','ALLY MCCOIST','JURGEN KLINSMANN','TONY ADAMS','LOTHAR MATTHAUS','BRYAN ROBSON','PAT JENNINGS'): print(n,[(ages[k],k[1],STAR.get(n,0)) for k in G if k[0]==n],end='; ')
