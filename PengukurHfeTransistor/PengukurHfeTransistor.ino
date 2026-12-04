// Pengukur hFE Transistor — ESP32 + LCD I2C 16x2
//
// Mengukur hFE (penguatan arus) transistor NPN yang dipasang di soket:
// emitor ke GND, kolektor ke simpul ukur, basis disuntik arus kecil
// dari ESP32 lewat salah satu dari dua resistor basis. ADC membaca
// tegangan kolektor (Vc), lalu:
//   Ic  = (3,3 - Vc) / Rc
//   hFE = Ic / Ib
//
// Dua rentang otomatis supaya satu alat bisa mengukur transistor
// penguat kecil sampai penguat besar:
//   - Rentang TINGGI: resistor basis 1M, Ib sekitar 2,6 uA
//     ((3,3 - 0,7) / 1.000.000). Dipakai dulu.
//   - Rentang RENDAH: resistor basis 100k, Ib sekitar 26 uA
//     ((3,3 - 0,7) / 100.000). Dipakai bila Vc di atas 3,0 V di
//     rentang tinggi (Ic terlalu kecil, resolusi kurang).
// GPIO basis yang tidak dipakai dijadikan INPUT (high-Z) supaya tidak
// mengganggu arus basis dari resistor yang aktif.
//
// Aturan pilih rentang (Vc = tegangan kolektor):
//   - Vc 0,3 - 3,0 V di rentang tinggi -> pakai hasil itu.
//   - Vc di atas 3,0 V di rentang tinggi -> pindah ke rentang rendah.
//   - Vc di bawah 0,3 V di rentang tinggi -> hFE di atas 1000,
//     tampil ">1000 (mungkin Darlington)".
//   - Vc sekitar 3,3 V di kedua rentang -> TIDAK ADA TRANSISTOR.
//
// Klasifikasi: di bawah 20 LEMAH/RUSAK (LED merah), 20-49 RENDAH,
// 50-400 BAGUS (LED hijau), di atas 400 TINGGI (LED hijau).
//
// Vbe transistor diasumsikan 0,7 V, jadi akurasi alat sekitar +-10%.
// Transistor yang diuji: NPN umum seperti 2N2222 atau BC547.
//
// Contoh angka (terverifikasi dari rumus):
//   hFE 100, Ib 2,6 uA  -> Ic 0,26 mA -> Vc 3,04 V (pindah rentang rendah)
//   hFE 100, Ib 26 uA   -> Ic 2,6 mA  -> Vc 0,7 V
//   hFE 200, Ib 2,6 uA  -> Ic 0,52 mA -> Vc 2,78 V
//   hFE 400, Ib 2,6 uA  -> Ic 1,04 mA -> Vc 2,26 V
//   hFE 50,  Ib 26 uA   -> Ic 1,3 mA  -> Vc 2,0 V
//   hFE 10,  Ib 26 uA   -> Ic 0,26 mA -> Vc 3,04 V (LEMAH)
//
// Wiring:
//   Emitor DUT (2N2222/BC547) -> GND
//   Kolektor DUT              -> simpul ukur (GPIO34, ADC) + Rc 1k ke 3V3
//   Basis DUT                 -> GPIO25 lewat resistor 100k (rentang rendah)
//   Basis DUT                 -> GPIO26 lewat resistor 1M (rentang tinggi)
//   LED merah LEMAH/RUSAK     -> GPIO32 lewat resistor 220 ohm ke GND
//   LED hijau BAGUS/TINGGI    -> GPIO33 lewat resistor 220 ohm ke GND
//   LCD SDA                   -> GPIO21
//   LCD SCL                   -> GPIO22
//   LCD VCC                   -> 5V, LCD GND -> GND
//   Catu                      -> USB 5V ke VIN ESP32
//
// Board: ESP32 DevKit (esp32:esp32:esp32), ESP32 core 4.0.0.
// Library: LiquidCrystal_I2C 1.1.2 (lihat folder libraries/).

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- konfigurasi pin & konstanta ----------
const uint8_t PIN_BASIS_RENDAH  = 25;    // basis lewat resistor 100k (Ib 26 uA)
const uint8_t PIN_BASIS_TINGGI  = 26;    // basis lewat resistor 1M (Ib 2,6 uA)
const uint8_t PIN_SENSE         = 34;    // baca tegangan kolektor (ADC)
const uint8_t PIN_LED_MERAH     = 32;    // LED merah, nyala bila LEMAH/RUSAK
const uint8_t PIN_LED_HIJAU     = 33;    // LED hijau, nyala bila BAGUS/TINGGI
const uint8_t PIN_SDA_LCD       = 21;    // SDA bus I2C
const uint8_t PIN_SCL_LCD       = 22;    // SCL bus I2C
const uint8_t ALAMAT_LCD        = 0x27;  // alamat I2C LCD 16x2
const uint8_t KOLOM_LCD         = 16;    // lebar LCD
const uint8_t BARIS_LCD         = 2;     // jumlah baris LCD
const uint32_t BAUD_SERIAL      = 115200;  // kecepatan Serial Monitor

// Rangkaian ukur: 3V3 -> Rc 1k -> kolektor DUT -> emitor DUT -> GND.
// Basis DUT disuntik Ib lewat resistor basis dari pin GPIO yang HIGH.
const float TEGANGAN_CATU_V     = 3.3f;    // tegangan catu ESP32 (volt)
const float TEGANGAN_VBE_V      = 0.7f;    // Vbe transistor, diasumsikan (volt)
const float RESISTOR_BASIS_RENDAH_OHM = 100000.0f;   // 100k (Ib sekitar 26 uA)
const float RESISTOR_BASIS_TINGGI_OHM = 1000000.0f;  // 1M (Ib sekitar 2,6 uA)
const float RESISTOR_KOLEKTOR_OHM = 1000.0f;         // Rc 1k (ohm)

// Arus basis tiap rentang, dari (3,3 - 0,7) / R basis.
const float ARUS_BASIS_RENDAH_A = (TEGANGAN_CATU_V - TEGANGAN_VBE_V)
                                  / RESISTOR_BASIS_RENDAH_OHM;  // 26 uA
const float ARUS_BASIS_TINGGI_A = (TEGANGAN_CATU_V - TEGANGAN_VBE_V)
                                  / RESISTOR_BASIS_TINGGI_OHM;  // 2,6 uA

// ADC ESP32 12-bit (0-4095 untuk 0-3,3 V): 1 hitung = 0,8 mV.
const uint16_t ADC_MAKSIMAL     = 4095;  // nilai ADC pada 3,3 V
const uint8_t JUMLAH_SAMPEL     = 16;    // rata-rata 16 bacaan ADC

// Batas tegangan kolektor (volt) untuk memilih rentang.
const float VC_RENDAH_MIN_V     = 0.3f;  // di bawah ini di rentang tinggi: hFE > 1000
const float VC_TINGGI_MAX_V     = 3.0f;  // di atas ini di rentang tinggi: pindah rentang rendah
const float VC_TIDAK_ADA_V      = 3.2f;  // sekitar 3,3 V di kedua rentang: tidak ada transistor

// Jeda supaya tegangan kolektor stabil setelah ganti rentang.
const uint32_t JEDA_GANTI_RENTANG_MS = 50;    // 50 ms
// Jeda antar pengukuran supaya LCD sempat dibaca.
const uint32_t JEDA_ANTAR_UKUR_MS    = 2000;  // 2 detik

// Ambang klasifikasi hFE.
const float HFE_LEMAH_MAX       = 20.0f;   // di bawah ini: LEMAH/RUSAK
const float HFE_RENDAH_MAX      = 50.0f;   // di bawah ini: RENDAH (mulai 20)
const float HFE_BAGUS_MAX       = 400.0f;  // sampai sini: BAGUS (mulai 50)
const float HFE_DARLINGTON_MIN  = 1000.0f; // di atas ini: mungkin Darlington

LiquidCrystal_I2C lcd(ALAMAT_LCD, KOLOM_LCD, BARIS_LCD);

// Hasil ukur: 0 = ada transistor (hFE terisi), 1 = tidak ada transistor,
// 2 = hFE di atas 1000 (mungkin Darlington).
enum HasilUkur : uint8_t { ADA_TRANSISTOR = 0, TIDAK_ADA = 1, DARLINGTON = 2 };

// ---------- ubah hitungan ADC menjadi volt ----------
float adcKeVolt(uint16_t nilaiAdc) {
  return nilaiAdc * TEGANGAN_CATU_V / ADC_MAKSIMAL;
}

// ---------- baca tegangan kolektor (rata-rata beberapa sampel) ----------
float bacaVc() {
  uint32_t jumlah = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    jumlah += analogRead(PIN_SENSE);
    delay(2);
  }
  return adcKeVolt(jumlah / JUMLAH_SAMPEL);
}

// ---------- aktifkan satu rentang basis, matikan yang lain ----------
// Pin basis yang aktif dijadikan OUTPUT HIGH (menyuntik Ib lewat
// resistornya); pin basis yang tidak dipakai dijadikan INPUT (high-Z)
// supaya tidak menarik arus basis tambahan.
void pilihRentang(bool rentangTinggi) {
  if (rentangTinggi) {
    pinMode(PIN_BASIS_RENDAH, INPUT);
    pinMode(PIN_BASIS_TINGGI, OUTPUT);
    digitalWrite(PIN_BASIS_TINGGI, HIGH);
  } else {
    pinMode(PIN_BASIS_TINGGI, INPUT);
    pinMode(PIN_BASIS_RENDAH, OUTPUT);
    digitalWrite(PIN_BASIS_RENDAH, HIGH);
  }
  delay(JEDA_GANTI_RENTANG_MS);
}

// ---------- matikan kedua suntikan basis ----------
void matikanBasis() {
  pinMode(PIN_BASIS_RENDAH, INPUT);
  pinMode(PIN_BASIS_TINGGI, INPUT);
}

// ---------- hitung hFE dari tegangan kolektor dan arus basis ----------
float hitungHfe(float vcVolt, float arusBasisA) {
  float arusKolektorA = (TEGANGAN_CATU_V - vcVolt) / RESISTOR_KOLEKTOR_OHM;
  if (arusKolektorA <= 0.0f || arusBasisA <= 0.0f) {
    return 0.0f;
  }
  return arusKolektorA / arusBasisA;
}

// ---------- ukur hFE (pilih rentang otomatis) ----------
// Mengisi hFE bila transistor terdeteksi. Mengembalikan HasilUkur.
HasilUkur ukurHfe(float &hfe) {
  hfe = 0.0f;
  // Coba dulu rentang tinggi (1M, Ib 2,6 uA).
  pilihRentang(true);
  float vcTinggi = bacaVc();
  if (vcTinggi < VC_RENDAH_MIN_V) {
    // Kolektor hampir ke GND walau Ib kecil: penguatan sangat besar.
    matikanBasis();
    return DARLINGTON;
  }
  if (vcTinggi <= VC_TINGGI_MAX_V) {
    // Vc dalam jangkauan: pakai hasil rentang tinggi.
    hfe = hitungHfe(vcTinggi, ARUS_BASIS_TINGGI_A);
    matikanBasis();
    return ADA_TRANSISTOR;
  }
  // Vc di atas 3,0 V: Ic terlalu kecil, pindah ke rentang rendah
  // (100k, Ib 26 uA) supaya resolusi lebih baik.
  pilihRentang(false);
  float vcRendah = bacaVc();
  matikanBasis();
  if (vcRendah >= VC_TIDAK_ADA_V) {
    // Vc sekitar 3,3 V di kedua rentang: tidak ada transistor.
    return TIDAK_ADA;
  }
  hfe = hitungHfe(vcRendah, ARUS_BASIS_RENDAH_A);
  return ADA_TRANSISTOR;
}

// ---------- klasifikasi hFE ----------
// Mengembalikan 0 = LEMAH/RUSAK, 1 = RENDAH, 2 = BAGUS, 3 = TINGGI.
uint8_t klasifikasiHfe(float hfe) {
  if (hfe < HFE_LEMAH_MAX) {
    return 0;
  }
  if (hfe < HFE_RENDAH_MAX) {
    return 1;
  }
  if (hfe <= HFE_BAGUS_MAX) {
    return 2;
  }
  return 3;
}

// ---------- atur LED sesuai klasifikasi ----------
// Merah nyala bila LEMAH/RUSAK; hijau nyala bila BAGUS/TINGGI;
// RENDAH: keduanya mati; tidak ada transistor: merah nyala.
void aturLed(uint8_t status, bool adaTransistor) {
  if (!adaTransistor) {
    digitalWrite(PIN_LED_MERAH, HIGH);
    digitalWrite(PIN_LED_HIJAU, LOW);
    return;
  }
  digitalWrite(PIN_LED_MERAH, status == 0 ? HIGH : LOW);
  digitalWrite(PIN_LED_HIJAU, status >= 2 ? HIGH : LOW);
}

void setup() {
  Serial.begin(BAUD_SERIAL);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  pinMode(PIN_LED_MERAH, OUTPUT);
  pinMode(PIN_LED_HIJAU, OUTPUT);
  digitalWrite(PIN_LED_MERAH, LOW);
  digitalWrite(PIN_LED_HIJAU, LOW);
  matikanBasis();
  Wire.begin(PIN_SDA_LCD, PIN_SCL_LCD);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Pengukur hFE");
  lcd.setCursor(0, 1);
  lcd.print("ESP32 + LCD I2C");
  Serial.println("Pengukur hFE transistor - ESP32 + LCD I2C");
  delay(1500);
}

void loop() {
  float hfe = 0.0f;
  HasilUkur hasil = ukurHfe(hfe);
  lcd.clear();
  if (hasil == TIDAK_ADA) {
    // Tidak ada transistor di soket.
    lcd.setCursor(0, 0);
    lcd.print("Tidak ada");
    lcd.setCursor(0, 1);
    lcd.print("transistor");
    aturLed(0, false);
    Serial.println("Tidak ada transistor terpasang.");
  } else if (hasil == DARLINGTON) {
    // Penguatan di atas 1000: kemungkinan transistor Darlington.
    lcd.setCursor(0, 0);
    lcd.print("hFE >1000");
    lcd.setCursor(0, 1);
    lcd.print("Darlington?");
    aturLed(3, true);
    Serial.println("hFE di atas 1000 (mungkin Darlington).");
  } else {
    uint8_t status = klasifikasiHfe(hfe);
    const char* labelStatus = (status == 0) ? "LEMAH/RUSAK"
                              : (status == 1) ? "RENDAH"
                              : (status == 2) ? "BAGUS" : "TINGGI";
    // Baris 1: nilai hFE. Baris 2: klasifikasi.
    lcd.setCursor(0, 0);
    lcd.print("hFE ");
    lcd.print(hfe, 0);
    lcd.setCursor(0, 1);
    lcd.print(labelStatus);
    aturLed(status, true);
    Serial.print("hFE: ");
    Serial.print(hfe, 1);
    Serial.print(", status: ");
    Serial.println(labelStatus);
  }
  delay(JEDA_ANTAR_UKUR_MS);
}
