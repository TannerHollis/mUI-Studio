// Exercises the parts of Elk that the transpiler supports.
let total = 0;
let name = "x";
let t = 0;

let add = function(a, b) { return a + b; };
let fib = function(n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); };
let loops = function() {
  let s = 0;
  for (let i = 0; i < 10; i++) {
    if (i === 2) { continue; }
    if (i === 6) { break; }
    s += i;
  }
  return s;
};
let tick = function(id, ev) { total += 1; log("tick " + str(total)); };
let stop = function() { cancel(t); };
let bad = function() { log("a"); get("nope", "x"); log("b"); };

log("add " + str(add(2, 3)));
log("fib " + str(fib(10)));
log("loops " + str(loops()));
name = name + "yz";
log(name);
log(typeof total);
log(str(1 && 0));
log(str(0 || 7));
log("n " + str(call("beep", 7)));
t = every(100, "tick");
after(50, "tick");
