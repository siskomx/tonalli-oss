/** Fixed-window counters. Expired entries are dropped so many addresses cannot grow the table. */
export function rateLimiter(now=Date.now) {
  const rates=new Map();let swept=0;
  return (key,maximum,period=60000)=>{
    const time=now();
    if(rates.size>1024&&time-swept>1000){swept=time;for(const [k,r] of rates)if(r.until<=time)rates.delete(k);}
    let rate=rates.get(key);
    if(!rate||rate.until<=time){rate={count:0,until:time+period};rates.set(key,rate);}
    return ++rate.count>maximum;
  };
}

/**
 * Sign-in attempts are counted per address, and per address and account, never for everyone
 * together: one device guessing passwords must not lock the others out.
 */
export function loginLimiter(limited) {
  return (kind,address,user)=>limited(`${kind}:${address}`,60)||(user!==undefined&&limited(`${kind}:${address}:${user}`,10));
}
