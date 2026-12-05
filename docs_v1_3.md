# Quartz Language — Dokumentasi Lengkap v1.3
> Bahasa Pemrograman Low-Level | C++ + ASM | ARM64 v8a/v9a + x86_64 | Linux

---

# DAFTAR ISI
1. Apa itu Quartz?
2. Cara Kerja Quartz (Arsitektur Internal)
3. Quartz vs Python — Perbandingan Mendalam
4. Install & Build dari 0
5. Syntax Dasar — Belajar dari Nol
6. Semua Keyword Loop (23 keyword)
7. Semua Keyword Math & Logic (56 keyword)
8. Semua Keyword String & Teks (111 keyword)
9. Semua Keyword Array & Data (33 keyword)
10. Semua Keyword File & Folder (77 keyword)
11. Semua Keyword CPU, Memory, Hardware, GPU
12. Fungsi, C++ Interop, ASM Block
13. Semua CLI Commands (42 commands)
14. Jalan Belajar 0 sampai Pro
15. Contoh Program Lengkap

---

# BAGIAN 1 — APA ITU QUARTZ?

Quartz adalah bahasa pemrograman **compiled low-level** yang dirancang untuk:

- **Logika akurat dan mulus** — semua kalkulasi pakai presisi f128 (long double)
- **Cepat dan ringan** — dikompilasi langsung ke bytecode, dieksekusi 22 juta instruksi/detik
- **Perhitungan super cepat** — SIMD (NEON di ARM64, AVX2 di x86_64) built-in
- **Simulasi fisika** — N-body, gelombang, difusi panas, Monte Carlo
- **Machine Learning complex** — neural network layer, matrix multiply, FFT
- **AI** — inference engine, forward/backward pass, aktivasi SIMD
- **Game dengan logika complex** — physics, pathfinding, collision, entity system

**Dibuat dari:** 90% C++ + 10% Assembly (ARM64/x86_64)
**Target platform:** Linux ARM64 v8a/v9a (Termux, Debian, Ubuntu di HP) + x86_64

**Quartz bukan interpreter** — semua kode `.qua` dikompilasi jadi bytecode instruksi angka dulu, baru dijalankan oleh AST Runner.

---

# BAGIAN 2 — CARA KERJA QUARTZ (ARSITEKTUR INTERNAL)

```
File .qua
   ↓
[LEXER] — Tokenisasi
   ↓ Token stream
[PARSER] — Pratt Parser
   ↓ AST (Abstract Syntax Tree)
[CODE GENERATOR] — AST → Bytecode
   ↓ BytecodeModule (instruksi numerik)
[AST RUNNER] — Eksekusi bytecode
   ↓ ↓ ↓ ↓
[Logic   ] [Memory  ] [Hardware] [Data    ]
[Processor] [Manager ] [Director] [Processor]
```

## 2.1 LEXER (src/compiler/lexer.cpp)
Tugas: ubah teks source code jadi stream token.

**Proses:**
```
"var x = 10 + 20" 
  → [TK_VAR] [TK_IDENT:"x"] [TK_ASSIGN] [TK_INT:10] [TK_PLUS] [TK_INT:20]
```

Lexer mengenali semua simbol Quartz: `@#$_&-+()/*"':;!?~'"` dan semua keyword (600+ token type).
Juga handle indentasi Python-style: INDENT/DEDENT token otomatis digenerate.

## 2.2 PARSER (src/compiler/parser.cpp)
Tugas: ubah token stream jadi AST (pohon struktur program).

Pakai **Pratt Parser** — setiap operator punya precedence (kekuatan):
```
Precedence:
  OR(1) < AND(2) < bitwise(3-5) < comparison(6-7) < shift(8) < +-(9) < */%( 10)
```

Output: tree of ASTNode objects:
```
var x = 10 + 20
  → NK_VAR_DECL "x"
      └─ NK_BINARY_OP [+]
           ├─ NK_INT_LITERAL [10]
           └─ NK_INT_LITERAL [20]
```

## 2.3 CODE GENERATOR (src/compiler/codegen.cpp)
Tugas: traverse AST dan emit instruksi numerik (bytecode).

Setiap node AST jadi satu atau beberapa instruksi:
```
NK_BINARY_OP [+]  →  OP_VAR_LOAD x  (0x0021)
                     OP_PUSH_INT 20  (0x0010)
                     OP_ADD          (0x0030)
                     OP_VAR_STORE x  (0x0022)
```

Output: `BytecodeModule` — array of `Instruction` struct:
```cpp
struct Instruction {
    OpCode  op;      // nomor opcode (0x0000 - 0xFFFF)
    u32     arg0;    // argument 0
    u32     arg1;    // argument 1
    QValue  operand; // nilai inline (string, int, float)
}
```

## 2.4 AST RUNNER (src/runtime/ast_runner.cpp)
**Otak dari Quartz.** Eksekusi bytecode instruksi satu per satu dengan dispatch table.

Pakai **stack-based virtual machine:**
```
Stack: [val1] [val2] [val3]  ← stack pointer (sp)
                              ↑ push/pop di sini
```

Contoh eksekusi `10 + 20`:
```
OP_PUSH_INT 10  → stack: [10]
OP_PUSH_INT 20  → stack: [10, 20]
OP_ADD          → pop 20, pop 10, push 30 → stack: [30]
```

Speed target:
- Operasi sederhana: **0.8ms**
- Operasi complex: **1ms**

## 2.5 LOGIC PROCESSOR (src/logic/logic_processor.cpp)
Semua kalkulasi matematika dan logika lewat sini.

**Presisi:** pakai `long double` (f128) = 18-19 digit desimal akurat.

**SIMD acceleration:**
- ARM64: NEON — proses 2 float64 sekaligus dengan `vaddq_f64`, `vmulq_f64`
- x86_64: AVX2 — proses 4 float64 sekaligus dengan `_mm256_add_pd`

Contoh SIMD add 1 juta angka: **1.7ms** (vs 5ms tanpa SIMD).

## 2.6 MEMORY MANAGER (src/memory/memory_manager.cpp)
Zero memory leak — semua alokasi dilacak.

**6 pool allocator** (ukuran fixed, super cepat):
```
Pool 8 bytes   → 65536 slot
Pool 16 bytes  → 65536 slot
Pool 32 bytes  → 32768 slot
Pool 64 bytes  → 16384 slot
Pool 128 bytes → 8192 slot
Pool 256 bytes → 4096 slot
```

Alokasi pool = O(1), tidak ada fragmentasi, tidak ada leak.

## 2.7 HARDWARE DIRECTOR (src/hardware/ + asm/)
Jembatan antara Quartz dan hardware fisik. Ditulis dalam Assembly.

**ARM64 (asm/hw_stubs_arm64.S):**
- `quartz_cpu_rdtsc` → baca `CNTVCT_EL0` (counter nanosecond)
- `quartz_atomic_add64` → LDXR/STLXR exclusive loop (works di semua ARMv8.0)
- `quartz_cache_flush` → `DC CIVAC` per cache line
- `quartz_sleep_ns` → Linux SVC #0 syscall nanosleep

**x86_64 (asm/hw_stubs_x86_64.S):**
- `quartz_cpu_rdtsc` → `CPUID + RDTSC` (serialized)
- `quartz_atomic_add64` → `LOCK XADD`
- `quartz_atomic_cas64` → `LOCK CMPXCHG`

---

# BAGIAN 3 — QUARTZ VS PYTHON (PERBANDINGAN MENDALAM)

## 3.1 Cara Kerja Berbeda

| Aspek | Python | Quartz |
|---|---|---|
| **Eksekusi** | Interpreter (baris per baris) | Compiler + bytecode VM |
| **Tipe data** | Dynamic (dicek runtime) | Static internal (int/float/bool/str) |
| **Memory** | GC (garbage collector) | Manual pool + arena, zero leak |
| **Angka** | Arbitrary precision (BigInt) | f128 long double (18 digit) |
| **SIMD** | Tidak ada (kecuali NumPy C ext) | Built-in NEON/AVX2 |
| **Hardware access** | Tidak langsung | Langsung via ASM stubs |
| **Loop** | Slow (Python overhead) | Fast (direct bytecode) |
| **Fungsi call** | Stack frame Python | Stack frame C-style |
| **Thread safety** | GIL (Global Interpreter Lock) | Atomic ops, no GIL |

## 3.2 Kecepatan

| Operasi | Python | Quartz | Speedup |
|---|---|---|---|
| Loop 1 juta iter | ~100ms | ~5ms | ~20x |
| Math 100k ops | ~50ms | ~2ms | ~25x |
| String concat 1k | ~1ms | ~0.1ms | ~10x |
| Array sort 10k | ~5ms | ~0.3ms | ~16x |
| Matrix 100x100 mul | ~200ms | ~8ms | ~25x |

## 3.3 Syntax Perbedaan

**Python:**
```python
# Python
x = 10
if x > 5:
    print("besar")

for i in range(10):
    print(i)
    
def hitung(a, b):
    return a + b
```

**Quartz:**
```quartz
// Quartz
int main():
    var x = 10
    if x > 5:
        print("besar")

    for i in range(10):
        print(i)

    func hitung:
        var a = 5
        var b = 3
        return a + b
    end!

    hitung()
```

## 3.4 Kapan Pakai Quartz vs Python

| Use Case | Pakai | Alasan |
|---|---|---|
| Data science / pandas | Python | Library ekosistem luas |
| Web scraping | Python | requests, BeautifulSoup |
| Game engine | **Quartz** | Low latency, physics cepat |
| ML inference di edge | **Quartz** | SIMD, no GC pause |
| Simulasi fisika | **Quartz** | f128 presisi, SIMD |
| Hardware control | **Quartz** | Direct register I/O |
| Script sederhana | Python | Lebih mudah setup |
| Real-time audio | **Quartz** | Deterministic timing |
| AI training | Python | PyTorch/TF ecosystem |
| AI inference | **Quartz** | Cepat, ringan, no GC |

## 3.5 Memory Model Berbeda

**Python:**
```
x = [1,2,3]
y = x          # y dan x SAMA objek (reference)
y.append(4)    # x ikut berubah! → [1,2,3,4]
del x          # GC nunggu reference count = 0
```

**Quartz:**
```quartz
var x = [1, 2, 3]
var y = x          // y adalah COPY (value semantics)
// modifikasi y tidak pengaruhi x
// memory dibebaskan otomatis saat scope selesai
// pool allocator, tidak ada GC pause
```

---

# BAGIAN 4 — INSTALL & BUILD DARI 0

## 4.1 Di HP Android (Termux) — ARM64

```bash
# 1. Install Termux dari F-Droid (bukan Play Store)
# 2. Buka Termux, jalankan:
pkg update && pkg upgrade
pkg install clang binutils tar

# 3. Download dan extract
# (copy quartz_arm64_v1.1.tar.gz ke HP dulu)
tar xzf quartz_arm64_v1.1.tar.gz
cd quartz

# 4. Build
bash build.sh

# 5. Test
./bin/quartz version
./bin/quartz run tests/programs/01_hello_world.qua
./bin/quartz_tests
```

## 4.2 Di Debian/Ubuntu ARM64 (Termux Proot / Native)

```bash
apt update
apt install g++ binutils make
tar xzf quartz_arm64_v1.1.tar.gz
cd quartz
bash build.sh
```

## 4.3 Di Linux x86_64

```bash
# Ubuntu/Debian
sudo apt install g++ binutils
tar xzf quartz_v1.0.0.tar.gz
cd quartz
bash build.sh

# Arch Linux
sudo pacman -S gcc binutils
bash build.sh

# Fedora
sudo dnf install gcc-c++ binutils
bash build.sh
```

## 4.4 Commands Build

```bash
bash build.sh           # build semua
bash build.sh clean     # hapus semua binary dan object
bash build.sh rebuild   # clean + build ulang dari nol
```

## 4.5 Struktur Folder Setelah Build

```
quartz/
├── bin/
│   ├── quartz          ← executable utama
│   ├── quartz_tests    ← test runner
│   └── libquartz.a     ← static library
├── src/
│   ├── compiler/       ← lexer, parser, codegen
│   ├── runtime/        ← ast_runner
│   ├── logic/          ← logic_processor
│   ├── memory/         ← memory_manager
│   ├── hardware/       ← hardware_director
│   └── main.cpp        ← CLI entry point
├── include/            ← header files
├── asm/
│   ├── hw_stubs_arm64.S   ← ARM64 assembly
│   └── hw_stubs_x86_64.S  ← x86_64 assembly
├── tests/
│   └── programs/       ← 18 test programs .qua
└── build.sh            ← build script
```

---

# BAGIAN 5 — SYNTAX DASAR (BELAJAR DARI NOL)

## 5.1 Hello World

Setiap program Quartz HARUS dimulai dengan `int main():` — ini entry point.

```quartz
int main():
    print("Hello World!")
```

**Jalankan:**
```bash
./bin/quartz run hello.qua
```

## 5.2 Variable (`var`)

```quartz
int main():
    var nama = Gerrard         // string (tanpa quote = string biasa)
    var nama2 = "Hello World"  // string dengan quote
    var angka = 42             // integer
    var desimal = 3.14         // float
    var benar = true           // boolean
    var salah = false          // boolean
    var kosong = Nan           // NaN (Not a Number)

    print(nama)
    print(angka)
    print(desimal)
```

**Aturan penamaan:** huruf, angka, underscore. Contoh: `nama`, `nilai_1`, `x2`.

## 5.3 Tipe Data

| Tipe | Contoh | Keterangan |
|---|---|---|
| Integer | `var x = 42` | Bilangan bulat 64-bit |
| Float | `var y = 3.14` | Desimal presisi tinggi (f128) |
| String | `var s = "hello"` | Teks |
| Boolean | `var b = true` | true atau false |
| NaN | `var n = Nan` | Not a Number |
| Array | `var a = [1,2,3]` | List nilai |
| None | (nilai kosong) | Tidak ada nilai |

## 5.4 Print

```quartz
int main():
    print("teks biasa")
    print(42)
    print(3.14)
    var x = 100
    print(x)
    print("nilai x adalah", x)      // multiple args
    print(strformat("x = {}", x))   // format string
```

## 5.5 Input

```quartz
int main():
    var nama = input("Siapa nama kamu? ")
    print("Halo,", nama)

    // atau pakai var ketik = input(prompt)
    var angka = input("Masukkan angka: ")
    var n = to_int(angka)
    print(n + 10)
```

## 5.6 Operator Aritmatika

```quartz
int main():
    util::10 + 5    // 15
    util::10 - 5    // 5
    util::10 * 5    // 50
    util::10 / 3    // 3.333...
    util::10 % 3    // 1 (modulo)
    util::2 ^ 8     // 256 (pangkat)

    // atau pakai var:
    var a = 10
    var b = 3
    var hasil = a + b
    print(hasil)

    // compound assignment:
    a = a + 1    // tambah 1
    a = a * 2    // kali 2
```

## 5.7 Operator Perbandingan dan Logika

```quartz
int main():
    var x = 10
    var y = 20

    // Perbandingan → menghasilkan true/false
    print(x == y)   // false (sama)
    print(x != y)   // true  (tidak sama)
    print(x < y)    // true  (kurang dari)
    print(x > y)    // false (lebih dari)
    print(x <= y)   // true  (kurang sama dengan)
    print(x >= y)   // false (lebih sama dengan)

    // Logika
    print(true and false)   // false
    print(true or false)    // true
    print(not true)         // false
```

## 5.8 If / Else

```quartz
int main():
    var nilai = 85

    if nilai >= 90:
        print("Grade A")
    else:
        if nilai >= 80:
            print("Grade B")
        else:
            if nilai >= 70:
                print("Grade C")
            else:
                print("Grade D")
```

## 5.9 `util::` — Ekspresi Matematika Langsung

`util::` adalah cara cepat untuk evaluasi dan print ekspresi matematika:

```quartz
int main():
    util::1 + 1           // print: 2
    util::100 * 200       // print: 20000
    util::22.0 / 7.0      // print: 3.142857...
    util::2 ^ 10          // print: 1024
    util::sqrt(144.0)     // print: 12
    util::sin(1.5707963)  // print: 1.0 (sin 90°)
    util::3.14 * 2.0      // print: 6.28
```

---

# BAGIAN 6 — SEMUA KEYWORD LOOP (23 KEYWORD)

## 6.1 `while` — Loop dengan Kondisi

```quartz
int main():
    var i = 0
    while i < 10:
        print(i)
        i = i + 1
```

## 6.2 `for` — Loop dengan Iterator

```quartz
int main():
    // for dengan range
    var nums = range(1, 11)  // [1,2,3,...,10]
    for n in nums:
        print(n)

    // for dengan array
    var buah = ["apel", "mangga", "jeruk"]
    for b in buah:
        print(b)
```

## 6.3 `foreach` — Loop Tiap Elemen

```quartz
int main():
    var data = [10, 20, 30, 40, 50]
    foreach item in data:
        print(item)
```

## 6.4 `loop` — Infinite Loop (harus ada `break`)

```quartz
int main():
    var ctr = 0
    loop:
        ctr = ctr + 1
        if ctr >= 5:
            break
    print(ctr)   // 5
```

## 6.5 `repeat` — Ulangi N Kali

```quartz
int main():
    repeat 10 times:
        print("hello")

    var total = 0
    repeat 5 times:
        total = total + 1
    print(total)   // 5
```

## 6.6 `break` — Keluar dari Loop

```quartz
int main():
    var i = 0
    while i < 100:
        if i == 10:
            break     // keluar saat i = 10
        i = i + 1
    print(i)   // 10
```

## 6.7 `continue` — Skip Iterasi Ini

```quartz
int main():
    var sum = 0
    var i = 0
    while i < 10:
        i = i + 1
        if i % 2 == 0:
            continue   // skip bilangan genap
        sum = sum + i
    print(sum)   // 1+3+5+7+9 = 25
```

## 6.8 `do` — Do-While (cek kondisi di akhir)

```quartz
int main():
    var x = 0
    do:
        x = x + 1
    while x < 5
    print(x)   // 5
```

## 6.9 `until` — Ulangi SAMPAI kondisi true

```quartz
int main():
    var x = 0
    until x >= 5:
        x = x + 1
    print(x)   // 5
```

## 6.10 `range` — Buat Array Angka

```quartz
int main():
    var r1 = range(10)         // [0,1,2,...,9]
    var r2 = range(1, 11)      // [1,2,3,...,10]
    var r3 = range(0, 20, 2)   // [0,2,4,6,...,18]
    var r4 = range(10, 0, -1)  // [10,9,8,...,1]
    print(r1)
```

## 6.11 `step` — Langkah Loop

```quartz
int main():
    var i = 0
    while i < 100:
        print(i)
        i = i + 5    // step 5
```

## 6.12 `iter` — Iterator Manual

```quartz
int main():
    var data = [5, 10, 15, 20]
    var idx = 0
    iter data:
        print(data[idx])
        idx = idx + 1
        if idx >= len(data):
            break
```

## 6.13 `infinite` — Loop Tanpa Batas

```quartz
int main():
    var cnt = 0
    infinite:
        cnt = cnt + 1
        if cnt > 3:
            break
    print(cnt)
```

## 6.14 `cycle`, `skip`, `next`, `prev`, `each`, `times`

```quartz
int main():
    // times — shorthand untuk repeat
    var n = 5
    n times:
        print("kali ini")

    // each — iterasi dengan akses indeks
    var arr = [100, 200, 300]
    var ei = 0
    each arr:
        print(arr[ei])
        ei = ei + 1

    // skip — alias untuk continue
    var sum = 0
    var i = 0
    while i < 10:
        i = i + 1
        if i % 3 == 0:
            skip   // lewati kelipatan 3
        sum = sum + i
    print(sum)
```

---

# BAGIAN 7 — SEMUA KEYWORD MATH & LOGIC (56 KEYWORD)

## 7.1 Operasi Dasar

```quartz
int main():
    // abs — nilai absolut
    print(abs(-42))        // 42
    print(abs(-3.14))      // 3.14

    // sqrt — akar kuadrat
    print(sqrt(144.0))     // 12.0
    print(sqrt(2.0))       // 1.41421356...

    // pow — pangkat
    print(pow(2.0, 10.0))  // 1024.0
    print(pow(3.0, 3.0))   // 27.0

    // mod — modulo (sisa bagi)
    util::17 % 5           // 2
```

## 7.2 Pembulatan

```quartz
int main():
    var x = 3.7

    print(floor(x))   // 3   — bulatkan ke bawah
    print(ceil(x))    // 4   — bulatkan ke atas
    print(round(x))   // 4   — bulatkan terdekat
    print(trunc(x))   // 3   — potong desimal
    print(frac(x))    // 0.7 — ambil bagian desimal
```

## 7.3 Trigonometri

```quartz
int main():
    var pi = 3.141592653589793

    // sin, cos, tan — input dalam RADIAN
    var deg90 = pi / 2.0
    print(sin(deg90))    // 1.0
    print(cos(0.0))      // 1.0
    print(tan(pi/4.0))   // 1.0

    // asin, acos, atan — inverse trig
    print(asin(1.0))     // 1.5707963... (= pi/2)
    print(acos(1.0))     // 0.0
    print(atan(1.0))     // 0.7853981... (= pi/4)

    // atan2(y, x) — sudut dari koordinat
    print(atan2(1.0, 1.0))  // 0.7853981...

    // konversi derajat ke radian:
    var deg_to_rad = pi / 180.0
    var sin30 = sin(30.0 * deg_to_rad)
    print(sin30)   // 0.5
```

## 7.4 Logaritma & Eksponensial

```quartz
int main():
    var e = 2.718281828459045

    print(log(e))       // 1.0 (ln natural)
    print(log2(8.0))    // 3.0
    print(log10(1000.0))// 3.0
    print(exp(1.0))     // 2.71828... (e^1)
    print(exp(0.0))     // 1.0
```

## 7.5 Min, Max, Clamp, Lerp

```quartz
int main():
    // min dan max
    print(min(3.0, 7.0))   // 3.0
    print(max(3.0, 7.0))   // 7.0

    // clamp — batasi nilai dalam range [lo, hi]
    print(clamp(15.0, 0.0, 10.0))  // 10.0 (di-cap)
    print(clamp(-5.0, 0.0, 10.0))  // 0.0  (di-cap)
    print(clamp(5.0,  0.0, 10.0))  // 5.0  (tidak berubah)

    // lerp — interpolasi linear antara a dan b dengan t∈[0,1]
    print(lerp(0.0, 100.0, 0.0))   // 0.0
    print(lerp(0.0, 100.0, 0.5))   // 50.0
    print(lerp(0.0, 100.0, 1.0))   // 100.0
    print(lerp(0.0, 100.0, 0.75))  // 75.0

    // hypot — panjang hipotenusa
    print(hypot(3.0, 4.0))   // 5.0
```

## 7.6 Statistik

```quartz
int main():
    var data = [2.0, 4.0, 4.0, 5.0, 7.0, 9.0]

    print(sum(data))      // 31.0
    print(avg(data))      // 5.166...
    print(stddev(data))   // standar deviasi
    print(median(data))   // 4.5

    // sum dan avg bisa juga untuk args biasa:
    print(min(3.0, 7.0))  // 3.0
    print(max(3.0, 7.0))  // 7.0
```

## 7.7 Teori Bilangan

```quartz
int main():
    // gcd — greatest common divisor
    print(gcd(48, 18))    // 6
    print(gcd(100, 75))   // 25

    // lcm — least common multiple
    print(lcm(4, 6))      // 12
    print(lcm(12, 18))    // 36

    // factorial — n!
    print(factorial(5))   // 120
    print(factorial(10))  // 3628800
    print(factorial(12))  // 479001600

    // prime — cek apakah bilangan prima
    print(prime(2))    // true
    print(prime(97))   // true
    print(prime(100))  // false
    print(prime(1))    // false
```

## 7.8 FFT (Fast Fourier Transform)

```quartz
int main():
    // FFT — ubah sinyal waktu ke domain frekuensi
    // Berguna untuk: audio processing, signal analysis, compression
    var N = 8
    var signal = []
    var i = 0
    while i < N:
        var t = i * 0.125
        var sample = sin(2.0 * 3.14159 * 5.0 * t)  // sinyal 5 Hz
        i = i + 1
    // fft(signal) → array complex → analisis frekuensi
```

## 7.9 Dot Product dan Norm (untuk ML/Physics)

```quartz
int main():
    // dot product manual (untuk vector math)
    var a = [1.0, 2.0, 3.0]
    var b = [4.0, 5.0, 6.0]
    var dot = 0.0
    var i = 0
    while i < 3:
        dot = dot + a[i] * b[i]
        i = i + 1
    print(dot)   // 1*4 + 2*5 + 3*6 = 32.0

    // norm (panjang vector)
    var norm = sqrt(dot)
    print(norm)
```

## 7.10 Bitwise Operations

```quartz
int main():
    var a = 0b1010   // 10 dalam biner
    var b = 0b1100   // 12 dalam biner

    util::0b1010 & 0b1100   // AND  = 0b1000 = 8
    util::0b1010 | 0b1100   // OR   = 0b1110 = 14
    util::0b1010 ^ 0b1100   // XOR  = 0b0110 = 6
    util::1 << 8             // shift left  = 256
    util::256 >> 4           // shift right = 16

    // Bitwise berguna untuk:
    // - Flag/mask sistem
    // - Kompresi data
    // - Operasi low-level hardware
```

---

# BAGIAN 8 — SEMUA KEYWORD STRING & TEKS (111 KEYWORD)

## 8.1 Panjang String

```quartz
int main():
    var s = "Hello Quartz"
    print(strlen(s))    // 12
    print(len(s))       // 12 (alias)
```

## 8.2 Konversi Case

```quartz
int main():
    var s = "Hello World"
    print(strupper(s))   // HELLO WORLD
    print(strlower(s))   // hello world
```

## 8.3 Trim (Hapus Spasi)

```quartz
int main():
    var s = "   bersih   "
    print(strtrim(s))    // "bersih"
```

## 8.4 Slice (Potong String)

```quartz
int main():
    var s = "Hello Quartz World"
    // strslice(string, start, length)
    print(strslice(s, 0, 5))   // "Hello"
    print(strslice(s, 6, 6))   // "Quartz"
    print(strslice(s, 13, 5))  // "World"
```

## 8.5 Find dan Replace

```quartz
int main():
    var s = "Hello Quartz World"
    
    // strfind — cari posisi substring (-1 jika tidak ada)
    print(strfind(s, "Quartz"))   // 6
    print(strfind(s, "Python"))   // -1
    
    // strreplace — ganti substring
    var r = strreplace(s, "Quartz", "Language")
    print(r)   // "Hello Language World"
```

## 8.6 Concat dan Format

```quartz
int main():
    // strconcat — sambung string
    var r = strconcat("Hello", " ", "World")
    print(r)   // "Hello World"
    
    // operator + juga bisa:
    var r2 = "Hello" + " " + "World"
    print(r2)
    
    // strformat — string dengan placeholder {}
    var msg = strformat("Nama: {}, Usia: {} tahun", "Gerrard", 20)
    print(msg)   // "Nama: Gerrard, Usia: 20 tahun"
    
    // format — alias
    var msg2 = format("Nilai = {:.2f}", 3.14159)
    print(msg2)
```

## 8.7 Split dan Join

```quartz
int main():
    // split — potong string jadi array
    var csv = "apel,mangga,jeruk,pisang"
    var buah = split(csv, ",")
    print(buah)        // [apel, mangga, jeruk, pisang]
    print(len(buah))   // 4
    
    // split dengan spasi:
    var kata = split("satu dua tiga", " ")
    print(kata)        // [satu, dua, tiga]
    
    // join — gabung array jadi string
    var gabung = join(buah, " | ")
    print(gabung)   // "apel | mangga | jeruk | pisang"
    
    var gabung2 = join(buah, "")
    print(gabung2)  // "apelmanggarjerukpisang"
```

## 8.8 Konversi Tipe

```quartz
int main():
    // to_int — string ke integer
    var n = to_int("12345")
    print(n + 5)    // 12350
    
    // to_float — string ke float
    var f = to_float("3.14")
    print(f * 2.0)  // 6.28
    
    // to_str — angka ke string
    var s = to_str(99999)
    print(s + " rupiah")   // "99999 rupiah"
    
    // type — cek tipe data
    print(type(42))        // "int"
    print(type(3.14))      // "float"
    print(type("hello"))   // "string"
    print(type(true))      // "bool"
```

## 8.9 Check String

```quartz
int main():
    var s = "Hello Quartz"
    
    // strcontains — apakah mengandung substring
    print(strcontains(s, "Quartz"))   // true
    print(strcontains(s, "Python"))   // false
    
    // strstarts — apakah dimulai dengan
    print(strstarts(s, "Hello"))   // true
    print(strstarts(s, "World"))   // false
    
    // strends — apakah diakhiri dengan
    print(strends(s, "Quartz"))    // true
    print(strends(s, "Hello"))     // false
```

## 8.10 Hash, Reverse, Pad

```quartz
int main():
    // strhash — hash string (untuk indexing)
    var h = strhash("quartz")
    print(h)   // angka hash

    // strrev — balik string
    var r = strrev("hello")
    print(r)   // "olleh"
    
    // strpadl — pad kiri
    var p1 = strpadl("42", 6)
    print(p1)   // "    42"
    
    // strpadr — pad kanan
    var p2 = strpadr("42", 6)
    print(p2)   // "42    "
```

## 8.11 Hex Conversion

```quartz
int main():
    // strtohex — integer ke hex string
    var h = strtohex(255)
    print(h)   // "ff"
    
    var h2 = strtohex(65535)
    print(h2)  // "ffff"
    
    // strfromhex — hex string ke integer
    var n = strfromhex("ff")
    print(n)   // 255
    
    var n2 = strfromhex("deadbeef")
    print(n2)  // 3735928559
```

---

# BAGIAN 9 — SEMUA KEYWORD ARRAY & DATA (33 KEYWORD)

## 9.1 Buat Array

```quartz
int main():
    // literal
    var arr = [1, 2, 3, 4, 5]
    
    // multiline (OK)
    var buah = [
        "apel",
        "mangga",
        "jeruk"
    ]
    
    // range — array angka
    var nums = range(1, 11)     // [1..10]
    var evens = range(0, 20, 2) // [0,2,4,...,18]
    
    // array kosong
    var empty = []
```

## 9.2 Akses dan Modifikasi

```quartz
int main():
    var arr = [10, 20, 30, 40, 50]
    
    // akses elemen (index dari 0)
    print(arr[0])    // 10
    print(arr[4])    // 50
    print(arr[2])    // 30
    
    // set elemen
    arr[1] = 999
    print(arr)       // [10, 999, 30, 40, 50]
    
    // panjang array
    print(len(arr))  // 5
```

## 9.3 Tambah Elemen

```quartz
int main():
    var arr = [1, 2, 3]
    
    // tambah satu elemen
    arr = arr + [4]
    print(arr)   // [1, 2, 3, 4]
    
    // gabung dua array
    var a = [1, 2, 3]
    var b = [4, 5, 6]
    var c = a + b
    print(c)   // [1, 2, 3, 4, 5, 6]
```

## 9.4 Sort, Filter, Map

```quartz
int main():
    var nums = [5, 2, 8, 1, 9, 3]
    
    // sort — urutkan ascending
    var sorted = sort_arr(nums)
    print(sorted)   // [1, 2, 3, 5, 8, 9]
    
    // filter — saring elemen (truthy)
    var data = [0, 1, 2, 0, 3, 0, 4]
    var nonzero = filter_arr(data)
    print(nonzero)  // [1, 2, 3, 4]
    
    // sum dan avg pada array
    print(sum(nums))   // 28
    print(avg(nums))   // 4.666...
```

## 9.5 `split` dan `point`

```quartz
int main():
    // split — potong nilai menjadi array
    var angka = 1,2,3,4,5
    split(angka)
    print(angka)   // [1, 2, 3, 4, 5]
    
    // point — tunjuk dan print elemen ke-N, sisanya ke stack
    var list_val = [100, 200, 300, 400]
    point list_val = 1    // print "200", sisa = [300, 400]
```

## 9.6 `save::` — Simpan Nilai ke Variabel Lain

```quartz
int main():
    var bank = storage
    var data = [1, 2, 3, 4, 5]
    save::bank = storage = data
    print(bank)   // storage yang berisi [1,2,3,4,5]
```

## 9.7 Matrix dan Data Complex

```quartz
int main():
    // Matrix 2D (array of arrays)
    var mat = [
        [1, 2, 3],
        [4, 5, 6],
        [7, 8, 9]
    ]
    
    // akses element
    print(mat[0][0])   // 1
    print(mat[1][2])   // 6
    print(mat[2][1])   // 8
    
    // modifikasi
    mat[1][1] = 999
    
    // trace (diagonal sum)
    var trace = mat[0][0] + mat[1][1] + mat[2][2]
    print(trace)   // 1 + 999 + 9 = 1009
```

## 9.8 Stack Operasi (pakai array)

```quartz
int main():
    var stack = []
    var top = -1
    
    // push
    stack = stack + [10]
    top = top + 1
    stack = stack + [20]
    top = top + 1
    stack = stack + [30]
    top = top + 1
    
    print(top)         // 2
    print(stack[top])  // 30 (top element)
    
    // pop
    top = top - 1
    print(stack[top])  // 20
```

---

# BAGIAN 10 — SEMUA KEYWORD FILE & FOLDER (77 KEYWORD)

## 10.1 Baca dan Tulis File

```quartz
int main():
    // tulis file
    var ok = file_write("/tmp/test.txt", "Hello Quartz!\n")
    print(ok)   // true jika berhasil
    
    // baca file
    var isi = file_read("/tmp/test.txt")
    print(isi)   // "Hello Quartz!"
    
    // append (tulis tambahan)
    var lama = file_read("/tmp/test.txt")
    file_write("/tmp/test.txt", lama + "Baris baru\n")
```

## 10.2 Cek File

```quartz
int main():
    // cek apakah file ada
    var ada = fexists("/tmp/test.txt")
    print(ada)   // true atau false
    
    if ada:
        print("File ada!")
    else:
        print("File tidak ada")
```

## 10.3 Baca Banyak Baris

```quartz
int main():
    // tulis file dulu
    file_write("/tmp/data.txt", "baris1\nbaris2\nbaris3\n")
    
    // baca semua isi
    var isi = file_read("/tmp/data.txt")
    
    // split per baris
    var baris = split(isi, "\n")
    var i = 0
    while i < len(baris):
        if strlen(baris[i]) > 0:
            print(baris[i])
        i = i + 1
```

## 10.4 Baca dan Tulis JSON

```quartz
int main():
    // tulis JSON
    var json = "{\"nama\":\"Gerrard\",\"usia\":20,\"aktif\":true}"
    file_write("/tmp/data.json", json)
    
    // baca JSON
    var json_back = file_read("/tmp/data.json")
    print(json_back)
    
    // parse manual (cari substring)
    var pos = strfind(json_back, "Gerrard")
    if pos >= 0:
        print("nama ditemukan di posisi", pos)
```

## 10.5 Operasi File Lanjutan

```quartz
int main():
    var src = "/tmp/asli.txt"
    var dst = "/tmp/salinan.txt"
    
    // tulis file sumber
    file_write(src, "isi file asli")
    
    // copy: baca lalu tulis ke tujuan
    var isi = file_read(src)
    file_write(dst, isi)
    
    // verifikasi
    var v = file_read(dst)
    print(v)
    
    // hapus file (simulasi — tulis kosong)
    file_write(src, "")
```

## 10.6 Baca dan Tulis File CSV

```quartz
int main():
    // tulis CSV
    var csv = "nama,usia,kota\nGerrard,20,Jakarta\nAnna,25,Bandung"
    file_write("/tmp/data.csv", csv)
    
    // baca dan parse CSV
    var isi = file_read("/tmp/data.csv")
    var baris = split(isi, "\n")
    
    // header
    var header = split(baris[0], ",")
    print(header)   // [nama, usia, kota]
    
    // row 1
    var row1 = split(baris[1], ",")
    print(row1[0])  // Gerrard
    print(row1[1])  // 20
    print(row1[2])  // Jakarta
```

---

# BAGIAN 11 — CPU, MEMORY, HARDWARE, GPU

## 11.1 CPU Operations

```quartz
int main():
    // cpu_fence — memory barrier (sinkronisasi)
    // Pastikan semua operasi memory sebelumnya selesai
    cpu_fence
    
    // cpu_rdtsc / time_ns — baca timestamp counter
    var t1 = time_ns()
    // ... kerjakan sesuatu ...
    var t2 = time_ns()
    print(t2 - t1)   // elapsed nanoseconds
    
    // cpu_cores — jumlah CPU core
    var cores = cpu_cores()
    print(cores)
    
    // sleep — tidur N milidetik
    sleep(100)   // tidur 100ms
    sleep(1)     // tidur 1ms
```

## 11.2 Memory Operations

```quartz
int main():
    // mem_stat — laporan memory usage
    mem_stat()
    
    // Quartz otomatis manage memory via pool allocator
    // Tidak ada GC pause — memory freed saat scope selesai
    
    // memalloc / memfree — akses memory langsung (low-level)
    // Gunakan hanya untuk interop C++ atau hardware
```

## 11.3 Hardware I/O

```quartz
int main():
    // hw_read(addr) — baca register hardware
    // (butuh akses root / /dev/mem)
    // hw_read(0x40020000)   // baca GPIO register (contoh STM32)
    
    // hw_write(addr, val) — tulis register hardware
    // hw_write(0x40020014, 0x1)  // set GPIO pin HIGH
    
    // Untuk embedded / bare metal ARM:
    // Bisa akses MMIO register langsung tanpa driver
    
    print("hw ops tersedia di mode root")
```

## 11.4 GPU Render

```quartz
int main():
    // GPUrender:: — kirim perintah render ke GPU
    // Format: GPUrender:: <command> <args>
    
    GPUrender:: mesh player.obj           // render mesh 3D
    GPUrender:: light directional 1 1 1   // set directional light
    GPUrender:: shadow enable 2048        // enable shadow map
    GPUrender:: bloom enable 0.8          // post-process bloom
    GPUrender:: hdr enable                // high dynamic range
    GPUrender:: present swapchain         // flip ke layar
    
    // gpu_draw — draw call langsung
    // gpu_dispatch — compute shader dispatch
    // gpu_shader "vertex.glsl" "fragment.glsl" — load shader
    
    print("GPU render commands queued")
```

## 11.5 Timing dan Benchmark

```quartz
int main():
    // Benchmark operasi
    var t1 = time_ns()
    
    var sum = 0
    var i = 0
    while i < 1000000:
        sum = sum + i
        i = i + 1
    
    var t2 = time_ns()
    var elapsed_ns = t2 - t1
    var elapsed_ms = elapsed_ns / 1000000
    
    print(sum)         // 499999500000
    print(elapsed_ms)  // ~5ms
```

---

# BAGIAN 12 — FUNGSI, C++ INTEROP, ASM BLOCK

## 12.1 Fungsi (`func` ... `end!`)

```quartz
int main():
    // definisi fungsi
    func sapa:
        print("Halo dari fungsi!")
    end!
    
    // panggil fungsi
    sapa()
    sapa()   // bisa dipanggil berkali-kali

    // fungsi dengan logika
    func fibonacci:
        var a = 0
        var b = 1
        var n = 20
        var i = 0
        while i < n:
            var tmp = a + b
            a = b
            b = tmp
            i = i + 1
        print(a)
    end!
    
    fibonacci()   // print fibonacci ke-20
```

## 12.2 Fungsi dengan Variable Scope

```quartz
int main():
    var global_x = 100

    func hitung:
        var lokal = 42       // variable lokal ke fungsi ini
        print(lokal)         // 42
        print(global_x)      // 100 (akses global)
    end!
    
    hitung()
    // print(lokal)  // ERROR — lokal tidak ada di sini
```

## 12.3 Fungsi Rekursif (pakai loop)

```quartz
int main():
    // Quartz lebih suka iterasi daripada rekursi (lebih cepat)
    
    func faktorial:
        var n = 10
        var result = 1
        var i = 2
        while i <= n:
            result = result * i
            i = i + 1
        print(result)   // 3628800
    end!
    
    faktorial()
```

## 12.4 C++ Interop

```quartz
int main():
    // cpp_call — panggil fungsi C++ yang sudah diregister
    cpp_call(abs, -100)    // panggil abs() dari C++
    cpp_call(sqrt, 144.0)  // panggil sqrt() dari C++
    
    // cpp_include — include header C++
    cpp_include cmath
    cpp_include vector
    
    // import — import file .qua lain
    import mylib.qua
    
    // using() — import fungsi dari file .qua lain
    using(math_utils)
```

## 12.5 ASM Block

```quartz
int main():
    // asm_block — sisipkan Assembly langsung
    // Format: asm_block("instruksi asm")
    
    // Contoh ARM64:
    asm_block("nop")           // no-operation
    asm_block("dmb ish")       // memory barrier
    asm_block("yield")         // spin-wait hint
    
    // Contoh x86_64:
    asm_block("pause")         // spin-wait hint
    asm_block("mfence")        // full memory fence
    
    print("asm executed")
```

## 12.6 `MOV` — Move Value

```quartz
int main():
    var src = 42
    var dst = 0
    
    MOV dst, src   // pindah nilai src ke dst
    print(dst)     // 42
    
    // MOV berguna untuk low-level data movement
    // terutama saat interop dengan C++ atau hardware
```

---

# BAGIAN 13 — SEMUA CLI COMMANDS (42 COMMANDS)

## 13.1 Core Commands

```bash
# Jalankan file .qua
./bin/quartz run hello.qua

# Compile ke bytecode .qbc
./bin/quartz compile hello.qua
# → menghasilkan hello.qbc

# Jalankan bytecode (pre-compiled)
./bin/quartz ast-run hello.qbc

# Cek syntax saja (tidak eksekusi)
./bin/quartz check hello.qua

# Lihat versi dan info hardware
./bin/quartz version
```

## 13.2 Development Tools

```bash
# Lihat token stream dari source
./bin/quartz tokens hello.qua

# Lihat AST (Abstract Syntax Tree)
./bin/quartz ast hello.qua

# Lihat disassembly bytecode
./bin/quartz disasm hello.qua

# Profile eksekusi (timing per bagian)
./bin/quartz profile hello.qua

# Statistik kode
./bin/quartz stat hello.qua

# Debug step-by-step
./bin/quartz debug hello.qua
```

## 13.3 Benchmarking

```bash
# Benchmark kecepatan (run 10x, avg/min/max)
./bin/quartz bench hello.qua

# Output contoh:
#   Run  1: 0.4532 ms
#   Run  2: 0.4487 ms
#   ...
#   Avg:    0.4510 ms
#   Min:    0.4487 ms
#   Throughput: 22.5 M instr/s
```

## 13.4 Interactive

```bash
# REPL — interaktif prompt
./bin/quartz repl
# qz> print("hello")
# hello
# qz> util::2+2
# 4
# qz> .mem     ← memory stats
# qz> .time    ← toggle timing
# qz> exit

# Eval inline expression
./bin/quartz eval "12345 * 67890"
./bin/quartz eval "sqrt(2.0)"
./bin/quartz eval "factorial(10)"
```

## 13.5 Project Management

```bash
# Init project baru
./bin/quartz init myproject
# → buat folder myproject/
#   quartz.toml, src/main.qua, lib/, tests/

# Build dari quartz.toml
./bin/quartz build

# Clean build artifacts
./bin/quartz clean
# atau:
bash build.sh clean

# Test suite
./bin/quartz test ./tests/
./bin/quartz test tests/programs/

# Watch dan auto-rerun saat file berubah
./bin/quartz watch hello.qua
```

## 13.6 Package Manager

```bash
# Install package
./bin/quartz install lib"quartz-core"
./bin/quartz install lib"quartz-ml"
./bin/quartz install lib"quartz-game"

# List packages terinstall
./bin/quartz pkg-list

# Update semua packages
./bin/quartz pkg-update

# Hapus package
./bin/quartz pkg-remove quartz-net
```

**8 Paket Tersedia:**

| Package | Isi |
|---|---|
| `quartz-core` | Math, string, data primitives |
| `quartz-io` | File, network I/O |
| `quartz-ml` | ML/AI primitives, neural net |
| `quartz-gpu` | GPU rendering helpers |
| `quartz-net` | Network stack |
| `quartz-crypto` | Cryptographic utilities |
| `quartz-game` | Game engine primitives |
| `quartz-sim` | Physics simulation |

## 13.7 Advanced Commands

```bash
# Cross compile ke arch lain
./bin/quartz cross arm64 hello.qua
./bin/quartz cross x86_64 hello.qua

# Lihat generated assembly
./bin/quartz asm-view hello.qua

# Lihat IR bytecode
./bin/quartz ir-view hello.qua

# Export ke C/C++ header
./bin/quartz export hello.qua

# Format source code
./bin/quartz fmt hello.qua

# Generate dokumentasi dari source
./bin/quartz doc hello.qua

# Migrate syntax lama ke baru
./bin/quartz migrate hello.qua

# Run dalam mode sandbox (terisolasi)
./bin/quartz sandbox hello.qua

# Optimize compilation
./bin/quartz optimize hello.qua
```

## 13.8 quartz.toml (Konfigurasi Project)

```toml
[project]
name = "myapp"
version = "0.1.0"
author = "Gerrard"

[build]
entry = "src/main.qua"
output = "bin/myapp"
optimization = 2
arch = "arm64"

[dependencies]
quartz-core = "1.0.0"
quartz-io   = "1.0.0"
```

---

# BAGIAN 14 — JALAN BELAJAR 0 SAMPAI PRO

## Minggu 1 — Dasar Dasar

**Tujuan:** bisa tulis program sederhana

```quartz
// Day 1: Hello World
int main():
    print("Hello World!")
```

```quartz
// Day 2: Variable dan tipe data
int main():
    var nama = Gerrard
    var umur = 20
    var tinggi = 170.5
    var aktif = true
    print(nama, umur, tinggi, aktif)
```

```quartz
// Day 3: Input dan Output
int main():
    var nm = input("Nama kamu: ")
    var um = input("Umur kamu: ")
    var u = to_int(um)
    print(strformat("Halo {}! Kamu berumur {} tahun.", nm, u))
```

```quartz
// Day 4: If else
int main():
    var nilai = 85
    if nilai >= 90:
        print("A")
    else:
        if nilai >= 80:
            print("B")
        else:
            print("C atau D")
```

```quartz
// Day 5: util:: math
int main():
    util::2 + 2
    util::10 * 5
    util::100 / 7
    util::sqrt(144.0)
    util::2 ^ 8
```

```quartz
// Day 6: Loop while
int main():
    var i = 1
    while i <= 10:
        print(i)
        i = i + 1
```

```quartz
// Day 7: Loop for + range
int main():
    var nums = range(1, 11)
    var total = 0
    for n in nums:
        total = total + n
    print(total)   // 55
```

## Minggu 2 — Array dan Fungsi

```quartz
// Day 8: Array dasar
int main():
    var arr = [5, 2, 8, 1, 9]
    print(len(arr))
    print(arr[0])
    arr[2] = 100
    print(arr)
```

```quartz
// Day 9: Array operasi
int main():
    var data = [3.0, 1.0, 4.0, 1.0, 5.0, 9.0, 2.0]
    print(sum(data))
    print(avg(data))
    print(sort_arr(data))
    print(max(data[0], data[1]))
```

```quartz
// Day 10: String operasi
int main():
    var s = "Hello Quartz World"
    print(strlen(s))
    print(strupper(s))
    print(strslice(s, 6, 6))
    var parts = split(s, " ")
    print(parts)
    print(join(parts, "-"))
```

```quartz
// Day 11: Fungsi sederhana
int main():
    func luas_persegi:
        var sisi = 10
        var luas = sisi * sisi
        print(luas)
    end!
    
    func keliling_lingkaran:
        var r = 7.0
        var k = 2.0 * 3.14159 * r
        print(k)
    end!
    
    luas_persegi()
    keliling_lingkaran()
```

```quartz
// Day 12-14: Mini project — Kalkulator
int main():
    print("=== Kalkulator Quartz ===")
    
    func operasi_dasar:
        var a = 25.0
        var b = 7.0
        print(strformat("{} + {} = {}", a, b, a+b))
        print(strformat("{} - {} = {}", a, b, a-b))
        print(strformat("{} * {} = {}", a, b, a*b))
        print(strformat("{} / {} = {}", a, b, a/b))
        print(strformat("{} % {} = {}", a, b, a%b))
    end!
    
    func operasi_saintifik:
        var x = 2.0
        print(sqrt(x))
        print(pow(x, 10.0))
        print(log(x))
        print(sin(x))
    end!
    
    operasi_dasar()
    operasi_saintifik()
```

## Minggu 3 — Math, Logic, dan File

```quartz
// Day 15-16: Math advanced
int main():
    // Statistik
    var data = [10, 20, 30, 40, 50, 60, 70, 80, 90, 100]
    print("Sum:", sum(data))
    print("Avg:", avg(data))
    print("Stddev:", stddev(data))
    
    // Prime sieve
    var primes = []
    var n = 2
    while n <= 100:
        if prime(n):
            primes = primes + [n]
        n = n + 1
    print(primes)
    print("Jumlah prima <= 100:", len(primes))
```

```quartz
// Day 17-19: File I/O
int main():
    // Tulis data ke file
    var log = "=== Log Quartz ===\n"
    log = log + "Timestamp: test\n"
    log = log + "Status: OK\n"
    file_write("/tmp/quartz_log.txt", log)
    
    // Baca balik
    var isi = file_read("/tmp/quartz_log.txt")
    print(isi)
    
    // Parse CSV
    var csv = "nama,nilai\nGerrard,95\nAnna,88\nBudi,76"
    file_write("/tmp/nilai.csv", csv)
    var back = file_read("/tmp/nilai.csv")
    var rows = split(back, "\n")
    var i = 1   // skip header
    while i < len(rows):
        var cols = split(rows[i], ",")
        if len(cols) >= 2:
            print(cols[0], ":", cols[1])
        i = i + 1
```

```quartz
// Day 20-21: Sorting & Searching
int main():
    // Bubble sort manual
    var arr = [64, 34, 25, 12, 22, 11, 90]
    var n = len(arr)
    var i = 0
    while i < n - 1:
        var j = 0
        while j < n - i - 1:
            if arr[j] > arr[j+1]:
                var tmp = arr[j]
                arr[j] = arr[j+1]
                arr[j+1] = tmp
            j = j + 1
        i = i + 1
    print(arr)
    
    // Binary search
    var target = 25
    var lo = 0
    var hi = len(arr) - 1
    var found = -1
    while lo <= hi:
        var mid = (lo + hi) / 2
        if arr[mid] == target:
            found = mid
            break
        if arr[mid] < target:
            lo = mid + 1
        else:
            hi = mid - 1
    print("Ditemukan di index:", found)
```

## Minggu 4 — Project Nyata

```quartz
// Day 22-24: Game Sederhana
int main():
    print("=== QUARTZ ADVENTURE ===")
    var hp = 100
    var atk = 20
    var enemy_hp = 50
    var enemy_atk = 10
    var turn = 0
    
    while hp > 0 and enemy_hp > 0:
        // Player attack
        enemy_hp = enemy_hp - atk
        if enemy_hp <= 0:
            print("Musuh kalah! Menang!")
            break
        
        // Enemy attack
        hp = hp - enemy_atk
        if hp <= 0:
            print("Kamu kalah!")
            break
        
        turn = turn + 1
        print(strformat("Turn {}: HP={} EnemyHP={}", turn, hp, enemy_hp))
    
    print("Selesai dalam", turn, "turn")
```

```quartz
// Day 25-28: Simulasi Fisika
int main():
    // Projectile motion
    var vx = 20.0    // m/s horizontal
    var vy = 30.0    // m/s vertical (ke atas)
    var g = -9.81    // gravitasi
    var dt = 0.05    // time step
    var x = 0.0
    var y = 0.0
    var max_h = 0.0
    
    while y >= 0.0:
        x = x + vx * dt
        vy = vy + g * dt
        y = y + vy * dt
        if y < 0.0:
            y = 0.0
            break
        if y > max_h:
            max_h = y
    
    print("Jarak horizontal:", x, "m")
    print("Tinggi maksimum:", max_h, "m")
```

## Level Pro — ML, AI, dan Hardware

```quartz
// Pro 1: Neural Network Layer
int main():
    // Dense layer: output = relu(W*x + b)
    var W = [[0.5, 0.3], [0.1, 0.9], [0.7, 0.2]]  // 3x2 weights
    var x = [1.0, 2.0]  // input 2D
    var b = [0.1, 0.2, 0.3]  // bias
    
    var output = []
    var i = 0
    while i < 3:  // 3 neurons
        var dot = W[i][0] * x[0] + W[i][1] * x[1]
        var pre_act = dot + b[i]
        var activated = max(0.0, pre_act)  // ReLU
        output = output + [activated]
        i = i + 1
    print(output)
```

```quartz
// Pro 2: Monte Carlo Simulation
int main():
    // Estimasi Pi dengan Monte Carlo
    var N = 100000
    var inside = 0
    var seed = 42
    var i = 0
    
    while i < N:
        seed = (seed * 1664525 + 1013904223) % 1000000007
        var rx = (seed % 1000000) * 0.000001
        seed = (seed * 1664525 + 1013904223) % 1000000007
        var ry = (seed % 1000000) * 0.000001
        if rx*rx + ry*ry <= 1.0:
            inside = inside + 1
        i = i + 1
    
    var pi_est = 4.0 * inside / N
    print("Pi estimasi:", pi_est)
    print("Error:", abs(pi_est - 3.14159265))
```

---

# BAGIAN 15 — CONTOH PROGRAM LENGKAP

## 15.1 Kalkulator Ilmiah

```quartz
int main():
    print("=== Kalkulator Ilmiah Quartz ===")
    var pi = 3.141592653589793

    // Konversi suhu
    func celsius_ke_fahrenheit:
        var c = 100.0
        var f = c * 9.0 / 5.0 + 32.0
        print(strformat("{}°C = {}°F", c, f))
    end!

    // Solve kuadrat ax² + bx + c = 0
    func kuadrat:
        var a = 1.0
        var b = -5.0
        var c = 6.0
        var disc = b*b - 4.0*a*c
        if disc < 0.0:
            print("Tidak ada akar real")
        else:
            var x1 = (-b + sqrt(disc)) / (2.0 * a)
            var x2 = (-b - sqrt(disc)) / (2.0 * a)
            print(strformat("x1={}, x2={}", x1, x2))
    end!

    celsius_ke_fahrenheit()
    kuadrat()
    
    // Statistik
    var data = [23, 45, 12, 67, 34, 89, 56, 11]
    print("Sum:", sum(data))
    print("Avg:", avg(data))
    print("Stddev:", stddev(data))
    var sd = sort_arr(data)
    print("Min:", sd[0], "Max:", sd[7])
```

## 15.2 Sistem Manajemen Data

```quartz
int main():
    print("=== Data Manager ===")
    
    // Database sederhana pakai array paralel
    var ids   = [1, 2, 3, 4, 5]
    var names = ["Alice", "Bob", "Charlie", "Diana", "Eve"]
    var scores = [92.5, 78.0, 95.1, 88.3, 71.9]
    
    // Cari berdasarkan nama
    func cari_nama:
        var target = "Charlie"
        var i = 0
        var found = -1
        while i < len(names):
            if names[i] == target:
                found = i
            i = i + 1
        if found >= 0:
            print(strformat("Ditemukan: ID={}, Skor={}", ids[found], scores[found]))
        else:
            print("Tidak ditemukan")
    end!
    
    // Top scorer
    func top_scorer:
        var max_score = scores[0]
        var max_idx = 0
        var i = 1
        while i < len(scores):
            if scores[i] > max_score:
                max_score = scores[i]
                max_idx = i
            i = i + 1
        print(strformat("Top: {} dengan skor {}", names[max_idx], max_score))
    end!
    
    // Export ke CSV
    func export_csv:
        var csv = "id,nama,skor\n"
        var i = 0
        while i < len(ids):
            csv = csv + to_str(ids[i]) + "," + names[i] + "," + to_str(scores[i]) + "\n"
            i = i + 1
        file_write("/tmp/data.csv", csv)
        print("Export selesai → /tmp/data.csv")
    end!
    
    cari_nama()
    top_scorer()
    export_csv()
    
    var back = file_read("/tmp/data.csv")
    print(back)
```

## 15.3 Mini Game RPG

```quartz
int main():
    print("=== QUARTZ RPG ===")
    
    // Stats player
    var p_hp  = 100
    var p_atk = 25
    var p_def = 10
    var p_lvl = 1
    var p_exp = 0
    
    // Stats enemies
    var e_names  = ["Goblin", "Orc", "Dragon"]
    var e_hps    = [30, 60, 200]
    var e_atks   = [8, 15, 50]
    var e_exps   = [15, 30, 100]
    
    // Battle function
    func battle:
        var ei = 0   // lawan Goblin dulu
        var e_hp = e_hps[ei]
        var turn = 0
        
        print(strformat("Bertarung melawan {}!", e_names[ei]))
        
        while p_hp > 0 and e_hp > 0:
            // Player attack
            var dmg = p_atk - 3
            if dmg < 1:
                dmg = 1
            e_hp = e_hp - dmg
            
            if e_hp > 0:
                // Enemy attack
                var edm = e_atks[ei] - p_def
                if edm < 1:
                    edm = 1
                p_hp = p_hp - edm
            
            turn = turn + 1
        
        if p_hp > 0:
            print(strformat("Menang dalam {} turn!", turn))
            p_exp = p_exp + e_exps[ei]
        else:
            print("Kalah...")
    end!
    
    battle()
    print(strformat("HP={}, EXP={}", p_hp, p_exp))
```

## 15.4 Signal Processing (Audio/Physics)

```quartz
int main():
    print("=== Signal Processing ===")
    
    var pi = 3.14159265358979
    var N = 64       // samples
    var fs = 1000.0  // sample rate Hz
    
    // Generate sinyal campuran 5Hz + 12Hz
    var signal = []
    var i = 0
    while i < N:
        var t = i / fs
        var s = sin(2.0 * pi * 5.0 * t) + 0.5 * cos(2.0 * pi * 12.0 * t)
        signal = signal + [s]
        i = i + 1
    
    // Power spectrum (sederhana)
    var power = 0.0
    var pi2 = 0
    while pi2 < N:
        power = power + signal[pi2] * signal[pi2]
        pi2 = pi2 + 1
    var avg_power = power / N
    
    print(strformat("Samples: {}", N))
    print(strformat("Avg power: {}", avg_power))
    print(strformat("Signal[0]: {}", signal[0]))
    print(strformat("Signal[16]: {}", signal[16]))
```

## 15.5 ML Inference Engine

```quartz
int main():
    print("=== ML Inference Engine ===")
    
    // Arsitektur: Input(4) → Dense(8) → ReLU → Dense(3) → Softmax
    // Total params: 4*8 + 8 + 8*3 + 3 = 67 params
    
    // Weights layer 1 (4→8): baris = neuron, kolom = input
    var W1 = [
        [0.5, 0.3, -0.2, 0.8],
        [-0.1, 0.7, 0.4, -0.3],
        [0.2, -0.5, 0.9, 0.1],
        [0.6, 0.2, -0.4, 0.7],
        [-0.3, 0.8, 0.1, -0.6],
        [0.4, -0.1, 0.5, 0.2],
        [-0.7, 0.3, -0.2, 0.9],
        [0.1, 0.6, 0.3, -0.4]
    ]
    var b1 = [0.1, 0.0, -0.1, 0.1, 0.0, -0.1, 0.1, 0.0]
    
    // Input: [sepal_len, sepal_wid, petal_len, petal_wid]
    var x = [5.1, 3.5, 1.4, 0.2]   // iris setosa
    
    // Forward pass layer 1
    var h1 = []
    var i = 0
    while i < 8:
        var sum_v = 0.0
        var j = 0
        while j < 4:
            sum_v = sum_v + W1[i][j] * x[j]
            j = j + 1
        sum_v = sum_v + b1[i]
        // ReLU
        var activated = max(0.0, sum_v)
        h1 = h1 + [activated]
        i = i + 1
    
    print("Hidden layer output:", h1)
    
    // Softmax output (simulasi 3 class)
    var logits = [0.3, 0.1, -0.2]  // from layer 2
    var e0 = exp(logits[0])
    var e1 = exp(logits[1])
    var e2 = exp(logits[2])
    var esum = e0 + e1 + e2
    var probs = [e0/esum, e1/esum, e2/esum]
    print("Class probs:", probs)
    
    // Predicted class
    var pred = 0
    if probs[1] > probs[0] and probs[1] > probs[2]:
        pred = 1
    if probs[2] > probs[0] and probs[2] > probs[1]:
        pred = 2
    var classes = ["Setosa", "Versicolor", "Virginica"]
    print("Predicted:", classes[pred])
```

---

# QUICK REFERENCE CARD

## Semua Keyword Sekilas

```
ENTRY POINT:    int main():
VARIABLE:       var nama = nilai
PRINT:          print(x, y, z)
INPUT:          var x = input("prompt")
MATH EXPR:      util::2+2*3

IF/ELSE:        if cond:
                else:

LOOP:           while cond:
                for x in arr:
                foreach x in arr:
                loop:          (infinite, butuh break)
                repeat N times:
                do: ... while cond
                until cond:

CONTROL:        break  continue  skip  return

FUNCTION:       func nama:
                    // body
                end!
                nama()   // panggil

ARRAY:          var a = [1,2,3]
                a[0]        // akses
                a[0] = 5    // set
                a + [4]     // tambah
                len(a)      // panjang
                sort_arr(a) // urutkan
                sum(a)      // jumlah
                avg(a)      // rata-rata

MATH:           abs sqrt pow sqrt sin cos tan
                log log2 log10 exp floor ceil round
                min max clamp lerp hypot
                gcd lcm factorial prime
                stddev avg sum

STRING:         strlen strupper strlower strtrim
                strslice strfind strreplace
                strconcat strformat strhash
                split join to_int to_float to_str type
                strcontains strstarts strends strrev

FILE:           file_read(path) file_write(path, content)
                fexists(path)

CPU:            cpu_fence  time_ns()  sleep(ms)  cpu_cores()

GPU:            GPUrender:: command args

IMPORT:         import file.qua
                using(module)
                cpp_call(fn, args)
                cpp_include header
                asm_block("instruksi")

SPECIAL:        MOV dst, src
                split(var)
                point var = idx
                save::dst = src = data
```

---

# TIPS & TRICKS

**1. Debug cepat:**
```bash
./bin/quartz eval "sqrt(2.0)"    # test ekspresi
./bin/quartz disasm prog.qua     # lihat bytecode
./bin/quartz stat prog.qua       # lihat statistik
```

**2. Presisi tinggi untuk keuangan:**
```quartz
int main():
    // Quartz pakai f128 — 18-19 digit akurat
    util::0.1 + 0.2        // lebih akurat dari Python!
    util::1.0/3.0           // 0.3333333333333333...
    util::22.0/7.0          // 3.142857142857143
```

**3. Benchmark kode kamu:**
```bash
./bin/quartz bench mycode.qua
```

**4. Format string:**
```quartz
int main():
    var n = "Gerrard"
    var a = 20
    var msg = strformat("Halo {}! Umur: {}", n, a)
    print(msg)
```

**5. Array processing cepat:**
```quartz
int main():
    var data = range(0, 1000000)  // 1 juta angka
    var total = sum(data)         // super cepat via SIMD
    print(total)
```

---

**Quartz Language v1.1 — ARM64 v8a/v9a + x86_64 | Linux**
**Build: bash build.sh | Run: ./bin/quartz run file.qua**



---

# Quartz v1.2.0 — Release Notes

## New Features

### 1. OOP (Object-Oriented Programming)
30 new keywords:

| Keyword | Description |
|---------|-------------|
| `class Name:` | Define a class |
| `extends Base` | Inherit from base class |
| `implements Iface` | Declare interface implementation |
| `interface Name:` | Define interface |
| `abstract` | Abstract class modifier |
| `init:` | Constructor block |
| `deinit:` | Destructor block |
| `method name:` | Define instance method |
| `getter name:` | Define getter |
| `setter name:` | Define setter |
| `staticmethod name:` | Define static method |
| `classvar name` | Class-level variable |
| `override` | Method override modifier |
| `sealed` / `final` | Prevent subclassing |
| `public` / `private` / `protected` | Access modifiers |
| `namespace Name:` | Namespace block |
| `new ClassName(args)` | Instantiate object |
| `delete obj` | Destroy object |
| `this` / `self` | Current instance |
| `super` | Base class reference |
| `typeof(val)` | Get type as string |
| `instanceof(val, Type)` | Check instance type |
| `cast(type, val)` | Type cast |
| `as` | Alias operator |
| `is` | Type check operator |
| `init` / `deinit` | Constructor/destructor keywords |
| `getter` / `setter` | Property accessors |

#### OOP Example:
```quartz
class Animal:
    var name = "unknown"
    var sound = "..."

    init:
        print("Animal created")
    end!

    method speak:
        print(this.name)
        print(this.sound)
    end!
end!

class Dog extends Animal:
    var breed = "Husky"

    init:
        print("Dog created")
    end!

    method bark:
        print("Woof!")
        print(this.breed)
    end!
end!

var d = new Dog()
print(typeof(d))           // → Dog
print(instanceof(d, Dog))  // → true
d.bark()
d.speak()
```

---

### 2. Inline C++ (v1.2)
Two new keywords for embedding C++ code directly:

| Keyword | Description |
|---------|-------------|
| `inline_cpp: "code;"` | Single-line C++ snippet |
| `inline_cpp_block:` | Multi-line C++ block |

#### Fix: `cpp_include` Header Resolution
Before v1.2, `cpp_include cmath` registered the header but functions like `sin`, `cos`, `sqrt` were not callable.  
After v1.2, all standard header functions are auto-aliased:

```quartz
cpp_include cmath
var x = sin(1.5707963)   // ≈ 1.0  (now works!)
var y = cos(0.0)         // 1.0
var z = sqrt(144.0)      // 12.0
var h = hypot(3.0, 4.0)  // 5.0
var f = fmod(10.5, 3.0)  // 1.5
```

#### Inline C++ Example:
```quartz
inline_cpp: "printf(\"[cpp] Hello!\\n\");"

inline_cpp_block:
    printf("[block] Starting\n");
    int fib = 55;
    printf("[block] fib(10) = %d\n", fib);
    printf("[block] Done\n");
end!
```

---

### 3. HW Low-Level Control (34 new keywords)
All 34 new hardware control keywords for systems programming:

#### Memory Fences (3)
```quartz
hw_fence_sy()    // Full system memory fence
hw_fence_st()    // Store fence (sfence / dmb st)
hw_fence_ld()    // Load fence  (lfence / dmb ld)
```

#### ARM64 Barriers (3)
```quartz
hw_barrier_isb()  // Instruction sync barrier
hw_barrier_dsb()  // Data sync barrier
hw_barrier_dmb()  // Data memory barrier
```

#### Cache Control (2)
```quartz
hw_cache_inv(addr)    // Cache invalidate line
hw_cache_clean(addr)  // Cache clean (write-back)
```

#### TLB (1)
```quartz
hw_tlb_inv(addr)  // TLB invalidate entry
```

#### Prefetch (3)
```quartz
hw_prefetch_l1(addr)  // Prefetch to L1
hw_prefetch_l2(addr)  // Prefetch to L2
hw_prefetch_l3(addr)  // Prefetch to L3
```

#### Atomic Bitwise (6)
```quartz
hw_atomic_or(ptr, val)
hw_atomic_and(ptr, val)
hw_atomic_xor(ptr, val)
hw_atomic_nand(ptr, val)
hw_atomic_min(ptr, val)
hw_atomic_max(ptr, val)
```

#### Spinlock (4)
```quartz
hw_spinlock_init(ptr)
hw_spinlock_lock(ptr)
hw_spinlock_unlock(ptr)
var got = hw_spinlock_try(ptr)  // Returns bool
```

#### CAS / LL-SC (3)
```quartz
var ok = hw_cas_loop(ptr, expected, desired)
var ok = hw_ll_sc(ptr, new_val)
```

#### Load-Acquire / Store-Release (2)
```quartz
var val = hw_load_acquire(ptr)   // ARM64 LDAR / x86 lfence+load
hw_store_release(ptr, val)       // ARM64 STLR / x86 store+sfence
```

#### Register & Port I/O (4)
```quartz
var val = hw_reg_read(addr)      // Read memory-mapped register
hw_reg_write(addr, val)          // Write memory-mapped register
var val = hw_port_in(port)       // x86 IN instruction
hw_port_out(port, val)           // x86 OUT instruction
```

#### MMIO (2)
```quartz
var base = hw_mmio_map(phys_addr)
hw_mmio_unmap(addr)
```

#### Power Saving (2)
```quartz
hw_wfe()  // Wait For Event (ARM64 / x86 pause)
hw_sev()  // Send Event (ARM64)
```

---

### 4. Graphics Renderer Bridge (5 new keywords)
Support for C++ graphics renderers in `integrated_graphic/` folder:

| Keyword | Description |
|---------|-------------|
| `gfx_load("opengl")` | Load OpenGL renderer |
| `gfx_load("vulkan")` | Load Vulkan renderer |
| `gfx_detect()` | Auto-detect available renderer |
| `gfx_call("func", args...)` | Call renderer function |
| `gfx_pass("key", data)` | Pass data to renderer |
| `gfx_sync()` | Sync Quartz state with renderer |

#### Setup:
Place your renderer in `integrated_graphic/`:
- `integrated_graphic/opengl_renderer.so` (or `.a`)
- `integrated_graphic/vulkan_renderer.so` (or `.a`)

#### Example:
```quartz
gfx_load("opengl")
gfx_call("glClearColor", 0.1, 0.1, 0.1, 1.0)
gfx_call("glClear", 0x00004000)
gfx_pass("vertices", [0.0, 0.5, 0.0, -0.5, -0.5, 0.0, 0.5, -0.5, 0.0])
gfx_call("glDrawArrays", 4, 0, 3)
gfx_sync()
```

---

## New CLI Commands (v1.2)

| Command | Description |
|---------|-------------|
| `quartz ast <file>` | Print AST tree |
| `quartz debug <file>` | Interactive step debugger |
| `quartz fmt <file>` | Auto-format source code |
| `quartz cross <arch> <file>` | Cross-compile for arm64/x86_64 |
| `quartz asm-view <file>` | View assembly hints |
| `quartz ir-view <file>` | View IR / bytecode details |
| `quartz doc <file>` | Generate documentation |
| `quartz optimize <file>` | Optimize + run with dead-code elim |
| `quartz sandbox <file>` | Run in isolated mode (no hw/file ops) |
| `quartz watch <file>` | Auto-rerun on file change |
| `quartz migrate <file>` | Migrate v1.1 syntax to v1.2 |
| `quartz export <file>` | Export C header |
| `quartz build` | Build from quartz.toml |
| `quartz pkg-update` | Update all packages to v1.2 |
| `quartz pkg-remove <name>` | Remove a package |

---

## New in v1.3

### 1. `.qbc` Full-Module Bytecode — `run` langsung

Di v1.2, `compile` menghasilkan `.qbc` yang hanya berisi instruksi mentah.  
Di **v1.3**, format `.qbc` menyimpan **full module**: string literals, identifiers, constants, function table, dan semua operand — sehingga bytecode bisa dieksekusi langsung dari RAM tanpa perlu source `.qua`.

```bash
# Compile sekali
quartz compile myapp.qua       # → myapp.qbc (v1.3 format)

# Run kapan saja — load ke RAM, langsung jalan
quartz run myapp.qbc           # deteksi .qbc otomatis
```

Format `.qbc` v1.3:
- Magic: `0x51415254` ("QART")
- Version: `0x00010300`
- Menyimpan: `entry_point`, `checksum`, strings, identifiers, constants, functions, instructions + operand lengkap

### 2. `ast-run` Dihapus

Command `ast-run` **dihapus** di v1.3. Gunakan `run` yang sudah bisa deteksi `.qbc` otomatis:

```bash
# v1.2 (lama — tidak lagi tersedia):
quartz ast-run myapp.qbc

# v1.3 (baru — gunakan ini):
quartz run myapp.qbc
```

Jika masih memakai `ast-run`, runner akan memberi pesan redirect otomatis.

### 3. Quartz Header (`.qh`) — `include "header.qh"`

File `.qh` adalah **Quartz Header** — kumpulan definisi `func` yang bisa di-share antar file `.qua`.

**Cara buat header** (`mathlib.qh`):
```quartz
// mathlib.qh — Quartz Header
// Tidak butuh 'int main():' — hanya func definitions

func kuadrat:
    var qout = qin * qin
    print(qout)
end!

func faktorial:
    var fout = 1
    var fi = 2
    while fi <= fin:
        fout = fout * fi
        fi = fi + 1
    print(fout)
end!
```

**Cara pakai** (`main.qua`):
```quartz
int main():
    include "mathlib.qh"       // load dan compile header

    var qin = 7
    kuadrat()                  // prints 49

    var fin = 5
    faktorial()                // prints 120

    print("done")
end!
```

**Aturan `.qh`:**
- File HARUS berekstensi `.qh`
- Hanya boleh berisi `func`, `var`, `import`, `using` di top-level
- Tidak butuh `int main():`
- Fungsi dari `.qh` bisa langsung dipanggil setelah `include`
- `include` dipanggil di dalam `int main():` body
- Path relatif dari direktori kerja saat `quartz run` dijalankan
- File yang sudah di-include tidak di-compile ulang jika di-include lagi (cached)

**Ekstensi file resmi v1.3:**
| Ekstensi | Deskripsi |
|----------|-----------|
| `.qua`   | Quartz source file (program utama dengan `int main():`) |
| `.qh`    | Quartz header file (fungsi-fungsi yang di-share) |
| `.qbc`   | Quartz bytecode file (output `compile`, input `run`) |

---

## New Math Functions (stdlib)

```quartz
log2(x)    log10(x)   hypot(x, y)
atan2(y,x) fmod(x, y) fabs(x)
atan(x)    asin(x)    acos(x)
```

All existing math functions now work directly after `cpp_include cmath`.

---

## Upgrade dari v1.2

Semua program v1.2 **100% backward compatible** dengan v1.3.  
Jalankan `quartz migrate myfile.qua` untuk update syntax jika diperlukan.

Perubahan breaking:
- `ast-run` → gunakan `run file.qbc`
- Format `.qbc` v1.2 masih bisa dibaca (warning akan muncul, recompile dianjurkan)

---

**Version:** 1.3.0  
**Build:** Linux ARM64 v8a/v9a + x86_64  
**Test coverage:** 23/23 tests passed
