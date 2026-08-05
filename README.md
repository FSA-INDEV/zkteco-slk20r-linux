# ZKTeco SLK20R Linux Driver & PAM Biometric Suite

A native Linux driver microservice, CLI tools, and Linux PAM module for the **ZKTeco Inc. SLK20R** USB biometric fingerprint reader using ZKTeco's official 64-bit Linux C SDK (`libzkfp.so`).

[![Platform: Linux x86_64](https://img.shields.io/badge/platform-Linux%20x86__64-blue.svg)](https://kernel.org)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![RAM Usage: ~12.5 MB](https://img.shields.io/badge/RAM%20Footprint-12.5%20MB-green.svg)](service/)

---

## 🌟 Key Features

- **100% Native Linux Architecture**: Zero Wine or Windows emulation required. Runs directly against Linux `libusb-1.0` and `libzkfp.so`.
- **Ultra Lightweight Web Microservice**: Uses only **12.5 MB RAM** (vs ~150 MB under Wine emulation).
- **Multi-Port HTTPS & HTTP Browser Compatibility**: Listens on HTTPS (`24308`, `8443`, `22003`) with SHA-256 self-signed SSL certificates and HTTP (`24008`, `8088`, `22001`) for instant ZKBioSecurity / ISSOnline web application integration.
- **Dynamic Hardware Lock Release**: On-demand USB device open/close leaves the SLK20R scanner open 24/7 for PC unlocking when idle.
- **Linux PAM Biometric Unlock (`pam_zkteco.so`)**: Unlock your Linux PC, `sudo` terminal commands, and Hyprland / Swaylock screen locks by touching the scanner—**no password typing needed**.
- **CLI Tools**:
  - `zk-enroll-user`: 3-touch fingerprint enrollment CLI tool with automatic template vector merging (`ZKFPM_DBMerge`).
  - `zk-verify-user`: Live fingerprint matching test utility.

---

## 🏗️ System Architecture

```mermaid
flowchart TD
    subgraph Hardware ["USB Hardware Subsystem"]
        A["ZKTeco SLK20R USB Device (1b55:0120)"] <--> B["/etc/udev/rules.d/99-zkteco.rules"]
    end

    subgraph NativeSDK ["Official 64-bit Linux C SDK"]
        B <--> C["libsilkidcap.so & libusb-1.0"]
        C <--> D["libzkfp.so (Biometric Engine)"]
    end

    subgraph ServiceLayer ["Native Driver Microservice (zk-issonline.service)"]
        D <--> E["service/zk-issonline-native"]
        E <--> F["Multi-Port HTTPS/HTTP (24308, 8443, 22003)"]
        F <--> G["ZKBioSecurity Web Application"]
    end

    subgraph PAMAuth ["Linux System PC Unlock & PAM"]
        D <--> H["/usr/lib/security/pam_zkteco.so (Native C PAM Module)"]
        H <--> I["/etc/pam.d/sudo & /etc/pam.d/hyprlock"]
        I <--> J["Instant Biometric Sudo & Desktop Unlock"]
    end
```

---

## 🚀 Quick Start & Installation

### Prerequisites
- Operating System: **Linux (x86_64)** (Arch Linux, Ubuntu, Debian, Fedora, Manjaro)
- Packages: `gcc`, `pam`, `libusb-compat` / `libusb-1.0`, `python3`, `openssl`
- Hardware: ZKTeco SLK20R USB Fingerprint Reader (`1b55:0120`)

### Installation Command
Clone or download this repository, then run the installer:

```bash
chmod +x install.sh
./install.sh
```

---

## 🖐️ Usage & Commands

### 1. Enroll Your Fingerprint
Run the 3-touch enrollment tool:
```bash
zk-enroll-user
```
Follow the on-screen prompts: place your finger 3 times on the SLK20R scanner. The tool merges your template vector and saves it to `~/.config/zkteco/fingerprint.tmpl` and `/etc/zkteco/templates/$USER.tmpl`.

### 2. Test Verification
Test live matching against your enrolled template:
```bash
zk-verify-user
```

### 3. Test `sudo` Biometric Authorization
Open a new terminal tab and run:
```bash
sudo -k && sudo whoami
```
Touch your enrolled finger on the SLK20R scanner—it will grant `root` access immediately!

### 4. Hyprland / Desktop Screen Locking
Lock your screen (`Super + L` in Hyprland):
```bash
hyprlock
```
Touch your enrolled finger on the SLK20R scanner to unlock your desktop!

---

## 📂 Repository Structure

```text
zkteco-slk20r-linux/
├── README.md                      # Comprehensive documentation
├── LICENSE                        # MIT License
├── install.sh                     # Automated installer script
├── pam/
│   └── pam_zkteco.c               # Native C PAM module for PC & Hyprland unlock
├── service/
│   ├── zk-issonline-native        # Multi-port Python/ctypes web microservice
│   └── zk-issonline.service       # Systemd user service unit file
├── tools/
│   ├── zk-enroll-user             # Fingerprint 3-touch enrollment CLI tool
│   └── zk-verify-user             # Live fingerprint match verification CLI tool
├── config/
│   ├── 99-zkteco.rules            # Udev rules for SLK20R USB permissions
│   ├── zkteco.conf                # ld.so.conf system library configuration
│   └── pam.d/                     # PAM configurations for sudo and hyprlock
│       ├── sudo
│       └── hyprlock
└── sdk/
    └── lib-x64/                   # Official 64-bit ZKTeco C Linux SDK (.so libraries)
```

---

## 📜 License

This project is licensed under the [MIT License](LICENSE). SDK binaries belong to ZKTeco Inc.
