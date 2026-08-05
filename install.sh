#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SDK_DEST="$HOME/.local/lib/zkteco-sdk"
SYSTEM_SDK_DEST="/usr/local/lib/zkteco"
BIN_DEST="$HOME/.local/bin"
SYSTEMD_DEST="$HOME/.config/systemd/user"

echo "========================================================================="
echo " ZKTeco SLK20R Biometric Driver & PAM Unlock Suite - Installer"
echo "========================================================================="

# 1. Install SDK Shared Libraries (User & System)
echo "[1/6] Installing 64-bit ZKTeco C SDK libraries..."
mkdir -p "$SDK_DEST"
sudo mkdir -p "$SYSTEM_SDK_DEST"

cp -r "$SCRIPT_DIR/sdk/lib-x64/"*.so* "$SDK_DEST/"

# Copy SDK libraries to /usr/local/lib/zkteco (excluding libsqlite3 to prevent system app conflicts)
sudo cp "$SCRIPT_DIR/sdk/lib-x64/libzkfp.so" "$SYSTEM_SDK_DEST/"
sudo cp "$SCRIPT_DIR/sdk/lib-x64/libsilkidcap.so" "$SYSTEM_SDK_DEST/"
sudo cp "$SCRIPT_DIR/sdk/lib-x64/libusb-0.1.so.4" "$SYSTEM_SDK_DEST/"
sudo cp "$SCRIPT_DIR/sdk/lib-x64/libcrypto.so.0.9.8" "$SYSTEM_SDK_DEST/"
sudo cp "$SCRIPT_DIR/sdk/lib-x64/libidkit.so.2" "$SYSTEM_SDK_DEST/"
sudo cp "$SCRIPT_DIR/sdk/lib-x64/libiomp5.so" "$SYSTEM_SDK_DEST/"
sudo cp "$SCRIPT_DIR/sdk/lib-x64/libzkfinger10.so" "$SYSTEM_SDK_DEST/"

# Generate SSL certificate for HTTPS browser connection if not present
if [ ! -f "$SDK_DEST/ssl_cert.pem" ]; then
    echo "  -> Generating SHA-256 SSL certificate for 127.0.0.1..."
    openssl req -x509 -newkey rsa:2048 -nodes \
      -keyout "$SDK_DEST/ssl_cert.pem" \
      -out "$SDK_DEST/ssl_cert.pem" \
      -subj "/CN=127.0.0.1" \
      -addext "subjectAltName=IP:127.0.0.1,IP:0.0.0.0,DNS:localhost" \
      -days 3650 >/dev/null 2>&1 || true
fi

# 2. Configure USB Udev Rules & ldconfig
echo "[2/6] Configuring USB device permissions and dynamic linker cache..."
sudo cp "$SCRIPT_DIR/config/99-zkteco.rules" /etc/udev/rules.d/99-zkteco.rules
sudo udevadm control --reload-rules && sudo udevadm trigger

echo "$SYSTEM_SDK_DEST" | sudo tee /etc/ld.so.conf.d/zkteco.conf >/dev/null
sudo ldconfig

# 3. Compile & Install PAM Module
echo "[3/6] Compiling and deploying Linux PAM module (pam_zkteco.so)..."
gcc -shared -fPIC "$SCRIPT_DIR/pam/pam_zkteco.c" -o "$HOME/.local/lib/pam_zkteco.so" -lpam -ldl
sudo cp "$HOME/.local/lib/pam_zkteco.so" /usr/lib/security/pam_zkteco.so

# 4. Install Executables & Service
echo "[4/6] Installing CLI tools and native web driver microservice..."
mkdir -p "$BIN_DEST" "$SYSTEMD_DEST"
cp "$SCRIPT_DIR/tools/zk-enroll-user" "$BIN_DEST/zk-enroll-user"
cp "$SCRIPT_DIR/tools/zk-verify-user" "$BIN_DEST/zk-verify-user"
cp "$SCRIPT_DIR/service/zk-issonline-native" "$BIN_DEST/zk-issonline-native"
chmod +x "$BIN_DEST/zk-enroll-user" "$BIN_DEST/zk-verify-user" "$BIN_DEST/zk-issonline-native"

cp "$SCRIPT_DIR/service/zk-issonline.service" "$SYSTEMD_DEST/zk-issonline.service"

# 5. Enable & Start Systemd Service
echo "[5/6] Starting background driver microservice (zk-issonline.service)..."
systemctl --user daemon-reload
systemctl --user enable --now zk-issonline.service

# 6. Configure PAM for sudo & hyprlock
echo "[6/6] Configuring PAM integration..."
if ! grep -q "pam_zkteco.so" /etc/pam.d/sudo; then
    sudo sed -i '2i auth\tsufficient\tpam_zkteco.so' /etc/pam.d/sudo
fi

if [ -f /etc/pam.d/hyprlock ] && ! grep -q "pam_zkteco.so" /etc/pam.d/hyprlock; then
    sudo sed -i '2i auth\tsufficient\tpam_zkteco.so' /etc/pam.d/hyprlock
fi

echo ""
echo "========================================================================="
echo " SUCCESS! ZKTeco SLK20R Biometric Suite Installed Successfully!"
echo "========================================================================="
echo ""
echo "Commands available:"
echo "  zk-enroll-user   - Enroll your fingerprint (3 touches)"
echo "  zk-verify-user   - Test live fingerprint matching"
echo ""
