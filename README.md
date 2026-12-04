# Pengukur hFE Transistor — ESP32 + LCD I2C

Transistor di lacimu masih bagus, atau sudah lemah? Alat kecil ini
mengukur hFE, angka penguatan arus transistor NPN, dan menampilkannya
langsung di LCD 16x2 — tanpa multimeter dengan fungsi hFE dan tanpa
menebak-nebak dari rangkaian yang gagal bunyi. Alat memilih rentang
ukur sendiri, jadi satu alat bisa mengukur transistor penguat kecil
sampai penguat besar, lengkap dengan klasifikasi LEMAH, RENDAH, BAGUS,
atau TINGGI plus dua LED status.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/NMxFVQe8vdU

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, menyuntik arus basis dan membaca ADC |
| LCD 16x2 I2C (0x27) | Tampil nilai hFE + status |
| Transistor yang diuji | NPN 2N2222 atau BC547, dipasang di soket |
| Resistor 1k | Resistor kolektor (Rc) |
| Resistor 100k | Resistor basis rentang rendah (Ib sekitar 26 uA) |
| Resistor 1M | Resistor basis rentang tinggi (Ib sekitar 2,6 uA) |
| LED merah + resistor 220 ohm | Menyala bila transistor LEMAH/RUSAK |
| LED hijau + resistor 220 ohm | Menyala bila transistor BAGUS/TINGGI |
| Soket transistor 3 pin | Tempat DUT (basis, kolektor, emitor) |
| Adaptor USB 5V 2A | Catu daya |

## Wiring

| Dari | Ke |
|---|---|
| Emitor DUT (2N2222/BC547) | GND |
| Kolektor DUT | Simpul ukur (ESP32 GPIO34, ADC) |
| Resistor kolektor 1k | 3V3 ke simpul ukur (kolektor DUT) |
| Basis DUT | GPIO25 lewat resistor 100k |
| Basis DUT | GPIO26 lewat resistor 1M |
| LED merah | GPIO32 lewat resistor 220 ohm ke GND |
| LED hijau | GPIO33 lewat resistor 220 ohm ke GND |
| LCD SDA | ESP32 GPIO21 |
| LCD SCL | ESP32 GPIO22 |
| LCD VCC | 5V |
| LCD GND | GND |
| Adaptor USB 5V | ESP32 VIN |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

hFE adalah perbandingan arus kolektor dengan arus basis: hFE = Ic / Ib.
ESP32 menyuntik arus basis (Ib) yang sudah diketahui lewat resistor
basis, lalu ADC membaca tegangan kolektor (Vc). Arus kolektornya
dihitung dari tegangan yang hilang di resistor kolektor:

```
Ib (1M)   = (3,3 - 0,7) / 1.000.000 = sekitar 2,6 uA
Ib (100k) = (3,3 - 0,7) / 100.000   = sekitar 26 uA
Ic        = (3,3 - Vc) / 1000
hFE       = Ic / Ib
```

Alat mengukur dulu dengan rentang tinggi (1M, Ib 2,6 uA). Bila Vc
berada di 0,3 - 3,0 V, hasil itu dipakai. Bila Vc di atas 3,0 V
(Ic terlalu kecil, resolusi kurang), alat pindah sendiri ke rentang
rendah (100k, Ib 26 uA). Bila Vc di bawah 0,3 V di rentang tinggi,
penguatannya di atas 1000 — tampil sebagai ">1000 (mungkin
Darlington)". Bila Vc sekitar 3,3 V di kedua rentang, berarti tidak
ada transistor di soket. GPIO basis yang tidak dipakai dijadikan
INPUT (high-Z) supaya tidak mengganggu arus basis.

Klasifikasi: di bawah 20 LEMAH/RUSAK (LED merah), 20-49 RENDAH,
50-400 BAGUS (LED hijau), di atas 400 TINGGI (LED hijau). Hasil
tampil di LCD dan dikirim juga ke Serial Monitor (115200 baud).

Contoh angka: hFE 100 dengan Ib 2,6 uA memberi Ic 0,26 mA dan
Vc 3,04 V (pindah ke rentang rendah); dengan Ib 26 uA memberi
Ic 2,6 mA dan Vc 0,7 V. hFE 200 dengan Ib 2,6 uA memberi Ic
0,52 mA dan Vc 2,78 V. hFE 400 dengan Ib 2,6 uA memberi Ic
1,04 mA dan Vc 2,26 V. hFE 50 dengan Ib 26 uA memberi Ic 1,3 mA
dan Vc 2,0 V. hFE 10 dengan Ib 26 uA memberi Ic 0,26 mA dan
Vc 3,04 V (LEMAH).

## Batas ukur

| Hal | Nilai |
|---|---|
| Rentang hFE | Sekitar 5 - 1000 (paling andal 20 - 400) |
| Klasifikasi LEMAH/RUSAK | Di bawah 20 |
| Klasifikasi RENDAH | 20 - 49 |
| Klasifikasi BAGUS | 50 - 400 |
| Klasifikasi TINGGI | Di atas 400 |
| Darlington | hFE di atas 1000 (Vc di bawah 0,3 V di rentang tinggi) |
| Tidak ada transistor | Vc sekitar 3,3 V di kedua rentang |
| Pin baca | GPIO34 (ADC 12-bit, 1 hitung = 0,8 mV) |
| Akurasi | Sekitar +-10% (Vbe diasumsikan 0,7 V) |

Perhatian: alat ini hanya untuk transistor NPN. Vbe transistor
diasumsikan 0,7 V, jadi hasilnya perkiraan dengan akurasi sekitar
+-10% — cukup untuk memilah transistor bagus dari yang lemah, bukan
untuk pengukuran laboratorium. Transistor harus dilepas dari
rangkaian sebelum diukur, dan dipasang dengan kaki yang benar
(emitor ke GND, kolektor ke simpul ukur, basis ke simpul basis).

## Konfigurasi di sketch

| Konstanta | Nilai bawaan | Arti |
|---|---|---|
| `PIN_BASIS_RENDAH` | 25 | Basis lewat resistor 100k (Ib 26 uA) |
| `PIN_BASIS_TINGGI` | 26 | Basis lewat resistor 1M (Ib 2,6 uA) |
| `PIN_SENSE` | 34 | Baca tegangan kolektor (ADC) |
| `PIN_LED_MERAH` | 32 | LED merah, nyala bila LEMAH/RUSAK |
| `PIN_LED_HIJAU` | 33 | LED hijau, nyala bila BAGUS/TINGGI |
| `PIN_SDA_LCD` | 21 | SDA bus I2C |
| `PIN_SCL_LCD` | 22 | SCL bus I2C |
| `ALAMAT_LCD` | 0x27 | Alamat I2C LCD 16x2 |
| `RESISTOR_KOLEKTOR_OHM` | 1000 | Resistor kolektor Rc |
| `VC_TINGGI_MAX_V` | 3.0 | Di atas ini pindah ke rentang rendah |
| `VC_RENDAH_MIN_V` | 0.3 | Di bawah ini di rentang tinggi: hFE di atas 1000 |
| `HFE_LEMAH_MAX` | 20 | Ambang LEMAH/RUSAK |
| `HFE_BAGUS_MAX` | 400 | Ambang atas BAGUS |
| `BAUD_SERIAL` | 115200 | Kecepatan Serial Monitor |

## Compile (terverifikasi)

- Board: ESP32 DevKit (esp32:esp32:esp32), ESP32 core 4.0.0, arduino-cli 1.6.0
- Sketch: 325.109 byte (24%) dari 1.310.720 byte flash
- RAM: 24.704 byte (7%) dari 327.680 byte
- Library: LiquidCrystal_I2C 1.1.2 (lihat folder `libraries/`)
