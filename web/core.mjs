export const FIXTURE = [
  {
    "symbol": "SPY",
    "price": 500,
    "change": 0.42
  },
  {
    "symbol": "QQQ",
    "price": 430,
    "change": -0.17
  },
  {
    "symbol": "DIA",
    "price": 390,
    "change": 0.31
  },
  {
    "symbol": "GLD",
    "price": 240,
    "change": 0.15
  },
  {
    "symbol": "CL=F",
    "price": 72.5,
    "change": -0.82
  },
  {
    "symbol": "BTC-USD",
    "price": 95000,
    "change": 1.12
  },
  {
    "symbol": "ETH-USD",
    "price": 3400,
    "change": -0.25
  },
  {
    "symbol": "IWM",
    "price": 205,
    "change": 0
  },
  {
    "symbol": "MSFT",
    "price": 400,
    "change": 1.12
  },
  {
    "symbol": "AAPL",
    "price": 200,
    "change": -0.63
  },
  {
    "symbol": "NVDA",
    "price": 120,
    "change": 2.08
  },
  {
    "symbol": "JPM",
    "price": 190,
    "change": -0.25
  }
];
export function tapeParser(onSnapshot){
 let rows=null,expected=0;
 return function(line){
  const start=/^BEGIN TAPE DEMO ([1-9]|1[0-2])$/.exec(line);
  if(start){rows=[];expected=Number(start[1]);return false;}
  if(!rows)return false;
  if(line==="END TAPE"){const result=rows;rows=null;if(result.length===expected){onSnapshot(result);return true;}return false;}
  const m=/^Q ([A-Z0-9.=^-]{1,12}) (-?\d{1,12}\.\d{2}) ([+-]\d{1,8}\.\d{2})$/.exec(line);
  if(!m||rows.length>=expected||rows.some(x=>x.symbol===m[1])){rows=null;return false;}
  const price=Number(m[2]),change=Number(m[3]);
  if(!Number.isFinite(price)||!Number.isFinite(change)){rows=null;return false;}
  rows.push({symbol:m[1],price,change});return false;
 };
}
export function lineReader(onLine){
 let line="",discard=false;
 return function(chunk){
  for(const c of chunk){
   if(c==="\n"){if(!discard)onLine(line.endsWith("\r")?line.slice(0,-1):line);line="";discard=false;}
   else if(!discard){if(line.length>=256){line="";discard=true;}else line+=c;}
  }
 };
}
