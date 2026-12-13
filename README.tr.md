# TuxManager7

[![English](https://img.shields.io/badge/English-0969da?style=for-the-badge)](README.md)

**Linux için Windows 7 Görev Yöneticisi**

TuxManager7, Petr Bena'nın
[Tux Manager](https://github.com/benapetr/TuxManager) uygulamasının bir
çatallamasıdır (fork); Windows 7 Görev Yöneticisi'ni kopyalar: aynı altı sekme,
menüler, sütunlar, düğmeler, iletişim kutuları, yeşil grafikler ve durum
çubuğu — gerçek Linux verileri üzerinde.

KDE Plasma için bir Windows 7 masaüstü olan
[Win7Nux](https://github.com/BuggingDev/Win7Nux) için yapıldı ve her Qt 6
masaüstünde çalışır. KDE Plasma'da ayrıca KWin üzerinden pencereleri listeler,
aralarında geçiş yapar, döşer ve üstte tutar.

Aynı Windows 7 görünümü içinde Windows 11 Görev Yöneticisi'nin düzenini de
alabilir; her iki düzenin de koyu teması vardır.

Windows 7 Processes sekmesinde **Ctrl+Shift+C** veya **Copy process IDs**
ile seçili süreç kimliklerini boşlukla ayrılmış bir liste olarak
kopyalayabilirsin.

Kopyaladığı her metnin, varsayılanın ve ölçümün bir kaynağı var:
[docs/windows7.md](docs/windows7.md).

## Ekran görüntüleri

Bunlar, TuxManager7'nin Win7Nux üzerindeki ekran görüntüleridir.

| Uygulamalar | Süreçler | Hizmetler |
| --- | --- | --- |
| <img src="screenshots/win7/applications.png" alt="Uygulamalar sekmesi" width="270"> | <img src="screenshots/win7/processes.png" alt="Süreçler sekmesi" width="270"> | <img src="screenshots/win7/services.png" alt="Hizmetler sekmesi" width="270"> |
| **Performans** | **Ağ** | **Kullanıcılar** |
| <img src="screenshots/win7/performance.png" alt="Performans sekmesi" width="270"> | <img src="screenshots/win7/networking.png" alt="Ağ sekmesi" width="270"> | <img src="screenshots/win7/users.png" alt="Kullanıcılar sekmesi" width="270"> |

Windows 11 düzeni ve koyu temalı Windows 7 düzeni:

| Süreçler | Performans |
| --- | --- |
| <img src="screenshots/win11/processes-dark.png" alt="Süreçler sayfası, Windows 11 düzeni, koyu" width="410"> | <img src="screenshots/win11/performance-dark.png" alt="Performans sayfası, Windows 11 düzeni, koyu" width="410"> |
| **Uygulama geçmişi** | **Ayrıntılar** |
| <img src="screenshots/win11/app-history-dark.png" alt="Uygulama geçmişi sayfası, Windows 11 düzeni, koyu" width="410"> | <img src="screenshots/win11/details-light.png" alt="Ayrıntılar sayfası, Windows 11 düzeni, açık" width="410"> |

<img src="screenshots/win7/processes-dark.png" alt="Süreçler sekmesi, Windows 7 düzeni, koyu" width="270">

## Ne yapar

- **Uygulamalar:** açık pencereler; Görevi Sonlandır, Geçiş Yap ve Yeni Görev...
  ile Windows menüsü (döşe, basamaklandır, küçült, büyüt, öne getir).
  Sürece Git, pencerenin sürecine atlar. KWin gerekir (KDE Plasma 6).
- **Süreçler:** Görüntü Adı, Kullanıcı Adı, CPU, Bellek (Özel Çalışma Kümesi) ve
  Açıklama, Sütunları Seç..., Süreci Sonlandır, Süreç Ağacını Sonlandır,
  Önceliği Ayarla, Bağlılığı Ayarla..., Dosya Konumunu Aç, Özellikler ve
  Hizmet(ler)e Git.
- **Hizmetler:** systemd hizmetleri ve Sürece Git; Hizmetler... tam hizmet
  listesini açar.
- **Performans:** CPU ve bellek göstergeleri ile geçmiş grafikleri, her CPU
  için ayrı grafik, çekirdek zamanları ve Fiziksel Bellek, Çekirdek Belleği ve
  Sistem değerleri. Kaynak İzleyici... tam Tux Manager performans görünümünü
  açar (diskler, ağ, GPU, takas alanı).
- **Ağ:** grafik ve her ağ bağdaştırıcısı için bir satır.
- **Kullanıcılar:** oturum açmış kullanıcılar ve oturumları.
- **Seçenekler:** Her Zaman Üstte, Kullanımda Küçült, Küçültünce Gizle ve
  Güncelleme Hızı Yüksek, Normal, Düşük ya da Duraklatıldı. Ctrl+Shift+Esc,
  Win7Nux'ta uygulamayı açar.
- **Windows 11 düzeni** (Görünüm > Windows 11 Düzeni ya da Ctrl+Shift+L):
  Windows 11 Görev Yöneticisi'nin sayfaları; Windows 11'in yerleştirdiği gibi
  yerleştirilir, arama kutusu, gezinme bölmesi ve komut çubuğuyla. Süreçler,
  uygulamaları ve süreçlerini ısı haritasıyla gruplar; Performans CPU, bellek,
  her diski, bağdaştırıcıyı ve GPU'yu gösterir; Kullanıcılar oturum açmış
  kullanıcıları listeler; Uygulama geçmişi, Başlangıç uygulamaları (masaüstünün
  otomatik başlatma girdileri), Ayrıntılar, Hizmetler ve Ayarlar izler.
- **Koyu tema** (Görünüm > Uygulama Teması: Açık, Koyu ya da Sistem Ayarını
  Kullan): her iki düzen için. Kvantum altında, masaüstünün kendi Kvantum
  teması makinenizde ilk seferde koyu yapılır; burada onun parçası gönderilmez.

## Kurulum

[Win7Nux](https://github.com/BuggingDev/Win7Nux) uygulamayı derler ve kurar.

Kendin derlemek için Qt 6 (temel ve araçlar) ile C++17 derleyicisi gerekir:

```bash
# Arch Linux / CachyOS
sudo pacman -S --needed base-devel qt6-base qt6-tools
git clone https://github.com/BuggingDev/TuxManager7.git
cd TuxManager7
mkdir build && cd build
qmake6 ../src
make -j"$(nproc)"
./taskmgr
```

Programın adı `taskmgr`. Ayarları, Tux Manager'ınkilerden ayrı olarak
`~/.config/TuxManager7` altında tutulur. `packaging`, `debian` ve Nix
dosyaları Tux Manager'a aittir ve TuxManager7 için değiştirilmemiştir.

## Katkıda bulunanlar

TuxManager7,
[Tux Manager](https://github.com/benapetr/TuxManager) ve katkıda bulunanları
temel alır; sistemi okuyan her şeyi onlar yazdı: süreçler, hizmetler,
kullanıcılar, CPU, bellek, diskler, ağ ve GPU. Lütfen Windows 7 görünümüyle
ilgili sorunları buraya, Tux Manager'ın kendisiyle ilgili sorunları yukarıya
bildirin.

## Lisans

GPL-3.0-or-later, Tux Manager ile aynı. Bkz. [LICENSE](LICENSE).
