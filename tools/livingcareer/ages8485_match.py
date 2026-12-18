import csv,json,glob,unicodedata,collections,re,sys,pickle
T=str.maketrans({'ø':'o','Ø':'O','ł':'l','Ł':'L','đ':'d','Đ':'D','ß':'ss','æ':'ae','Æ':'AE','ı':'i','ð':'d','þ':'th','ö':'o','ü':'u'})
def nm(s):
    s=unicodedata.normalize('NFD',s.translate(T)); s=''.join(c for c in s if not unicodedata.combining(c)).upper()
    return ' '.join(re.sub(r"[^A-Z ]",'',s.replace('-',' ')).split())
def walk(o):
    if isinstance(o,dict):
        if isinstance(o.get('players'),list) and 'team' in o: yield o
        for v in o.values():
            if isinstance(v,(dict,list)): yield from walk(v)
    elif isinstance(o,list):
        for v in o: yield from walk(v)
G={}   # (name,nat,keeper) -> dict
for f in sorted(glob.glob('/home/claude/rigo/bin/data_json/worlds/8485/teams/*.json')):
    c=f.split('/')[-1][:-5]
    if c.startswith('CUSTOM'): continue
    for t in walk(json.load(open(f))):
        if len(t['players'])!=16: continue
        for p in t['players']:
            k=(p['player_name'],p['nationality'],p['position']==0)
            g=G.setdefault(k,dict(price=0,files=set(),teams=set(),rec=set())); g['price']=max(g['price'],p['price']); g['files'].add(c); g['teams'].add(t['team']['team_name']); g['rec'].add((p['position'],p['price']))
print(len(G),'people')
R=[];full=collections.defaultdict(list);sur=collections.defaultdict(list)
NK=['key_transfermarkt','key_worldfootball','key_soccerbase','key_national_football_teams','key_uefa','key_11v11','key_footballdatabase_eu','key_eu_football_info','key_kicker','key_serie_a','key_fbref']
for r in csv.DictReader(open('/tmp/reep.HLmw/people.csv',encoding='utf8')):
    d=r['date_of_birth']
    if len(d)<4 or not d[:4].isdigit() or r['type'] not in('player','coach'): continue
    y=int(d[:4]); 
    if not 1940<=y<=1969: continue
    mon=int(d[5:7]) if d[5:7].isdigit() else 6
    age=1984-y-(1 if mon>8 else 0)
    names={nm(r['name']),nm(r['full_name'])}-{''}
    i=len(R); R.append((age,r['nationality'],'oal' in r['position'],r['position'],sum(bool(r[k]) for k in NK),r['name']))
    for n in names:
        full[n].append(i)
        w=n.split()
        if len(w)>1: sur[w[-1]].append((' '.join(w[:-1]),i))
# which nationality strings a game code means
votes=collections.defaultdict(collections.Counter)
for (n,nat,gk),g in G.items():
    ids=set(full.get(nm(n),()))
    if len(ids)==1 and ' ' in nm(n): votes[nat][R[next(iter(ids))][1]]+=1
NAT={}
for k,c in votes.items():
    s=sum(v for a,v in c.items() if a); NAT[k]={a for a,v in c.items() if a and v>=max(2,s*.04)}
def natok(nat,i): 
    a=R[i][1]; return 0 if not a or nat not in NAT or not NAT[nat] else 1 if a in NAT[nat] else -1
def lev1(a,b):
    if a==b: return True
    if abs(len(a)-len(b))>1: return False
    if len(a)==len(b):
        d=[i for i in range(len(a)) if a[i]!=b[i]]
        return len(d)==1 or (len(d)==2 and d[1]==d[0]+1 and a[d[0]]==b[d[1]] and a[d[1]]==b[d[0]])
    if len(a)>len(b): a,b=b,a
    return any(b[:i]+b[i+1:]==a for i in range(len(b)))
NICK={'MATT':'MATTHEW','ROB':'ROBERT','BOB':'ROBERT','STEVE':'STEVEN','CHRIS':'CHRISTOPHER','MIKE':'MICHAEL','MICK':'MICHAEL','ANDY':'ANDREW','TONY':'ANTHONY','DAVE':'DAVID','PHIL':'PHILIP','NICK':'NICHOLAS','JIM':'JAMES','JIMMY':'JAMES','JOE':'JOSEPH','TOM':'THOMAS','TOMMY':'THOMAS','DAN':'DANIEL','DANNY':'DANIEL','KEN':'KENNETH','KENNY':'KENNETH','LES':'LESLIE','RON':'RONALD','RAY':'RAYMOND','GREG':'GREGORY','BILLY':'WILLIAM','WILLIE':'WILLIAM','SASHA':'ALEKSANDR','SANDY':'ALEXANDER','ALEX':'ALEXANDER','BEN':'BENJAMIN','ED':'EDWARD','EDDIE':'EDWARD','TERRY':'TERENCE','GARY':'GARRY','STUART':'STEWART','JOHN':'JONATHAN','VINNIE':'VINCENT','PADDY':'PATRICK','PAT':'PATRICK','SEAN':'SHAUN','JEFF':'JEFFREY','GEOFF':'GEOFFREY','PETE':'PETER','DON':'DONALD','DOUG':'DOUGLAS','FRED':'FREDERICK','CHARLIE':'CHARLES','RICKY':'RICHARD','RICHIE':'RICHARD','RICK':'RICHARD'}
def first_ok(a,b):
    a0,b0=a.split()[0],b.split()[0]
    return a0==b0 or (len(a0)>2 and b0.startswith(a0)) or (len(b0)>2 and a0.startswith(b0)) or NICK.get(a0)==b0 or NICK.get(b0)==a0 or (len(a0)>=4 and lev1(a0,b0))
def plaus(age,gk,price):
    hi=42 if gk else 37 if price>=20 else 40
    lo=18 if price>=22 else 16
    return lo<=age<=hi
def pick(c,nat,gk,price,need):
    c=[i for i in set(c) if plaus(R[i][0],gk,price) and natok(nat,i)>=need and (not R[i][3] or R[i][2]==gk)]
    if not c: return None
    b=max(natok(nat,i) for i in c); c=[i for i in c if natok(nat,i)==b]
    if len({R[i][0] for i in c})==1: return c[0]
    c.sort(key=lambda i:-R[i][4])
    if price>=12 and R[c[0]][4]>=R[c[1]][4]+2: return c[0]
    ages=sorted(R[i][0] for i in c)
    if ages[-1]-ages[0]<=2: return c[0]
    return None
surk=list(sur); bylen=collections.defaultdict(list)
for s in surk: bylen[(s[0],len(s))].append(s)
how=collections.Counter(); out={}
for (n,nat,gk),g in G.items():
    k=nm(n); p=g['price']; r=None; w=k.split(); h=''
    r=pick(full.get(k,()),nat,gk,p,0 if len(w)>1 else 1); h='exact'
    if r is None and len(w)>1 :
        c=[i for f,i in sur.get(w[-1],()) if f and first_ok(' '.join(w[:-1]),f)]
        r=pick(c,nat,gk,p,1); h='first'
    if r is None and len(w)>1 and len(w[-1])>=5:
        c=[]
        for L in (-1,0,1):
            for s in bylen[(w[-1][0],len(w[-1])+L)]:
                if s!=w[-1] and lev1(s,w[-1]): c+= [i for f,i in sur[s] if f and f.split()[0]==w[0]]
        r=pick(c,nat,gk,p,1); h='typo'
    if r is None and len(w)>1:    # swapped
        r=pick(full.get(' '.join(reversed(w)),()),nat,gk,p,1); h='swap'
    if r is None: how['none']+=1
    else: how[h]+=1; out[(n,nat,gk)]=(R[r][0],R[r][5],h)
print(how)
for lo,hi in((36,50),(25,36),(15,25),(0,15)):
    a=[k for k,g in G.items() if lo<=g['price']<hi]; print(lo,len(a),sum(k in out for k in a)*100//len(a))
pickle.dump((G,out,NAT),open('m.pkl','wb'))
miss=sorted([(-g['price'],k) for k,g in G.items() if k not in out])
print([ (k[0],-p,sorted(G[k]['teams'])[0]) for p,k in miss if p<=-31])
import random; random.seed(1)
print(random.sample([(k,v) for k,v in out.items() if v[2] in('first','typo','swap')],40))
