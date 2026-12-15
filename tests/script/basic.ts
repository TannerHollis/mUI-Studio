# Exercises the parts of the language that the transpiler supports.
var total = 0
var t = 0
var name = "x"
array data[4] = 5, 6, 7, 8

func add(a, b) { return a + b }

func fib(n) {
    if n < 2 { return n }
    return fib(n - 1) + fib(n - 2)
}

func loops() {
    var s = 0
    var i = 0
    while i < 10 {
        if i = 6 { return s }
        if i <> 2 { s = s + i }
        i = i + 1
    }
    return s
}

func tick() {
    total = total + 1
    print "tick ", total
}

func nothing() { var a = 1 }
func five() { return 5 }
func stop(who, ev) { cancel(t) }

func bad(who, ev) {
    print "a"
    var x = data[9]
    print "b"
}

print "add ", add(2, 3)
print "fib ", fib(10)
print "loops ", loops()
data[1] = 60, 70
print "arr ", data[0] + data[1] + data[2] + data[-1]
print "eq ", name = "x"
print "n ", call("beep", 7)
var r = five()
r = nothing()
print "nor ", r
t = every(100, "tick")
after(50, "tick")
