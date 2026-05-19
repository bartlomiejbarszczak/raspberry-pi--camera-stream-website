#!/usr/bin/env python3
"""
System 2 kamer: CSI (Picamera2) + USB Grabber (OpenCV)
Sterowanie serwami przez servo_daemon (Unix Socket)
"""

from flask import Flask, Response, render_template, jsonify, request
from flask_httpauth import HTTPBasicAuth
from werkzeug.security import generate_password_hash, check_password_hash
from picamera2 import Picamera2
from picamera2.encoders import JpegEncoder
from picamera2.outputs import FileOutput
import cv2
import io
import threading
import time
import socket
import numpy as np
from ultralytics import YOLO

app = Flask(__name__)
auth = HTTPBasicAuth()

# ─────────────────────────────────────────────
#  Konfiguracja
# ─────────────────────────────────────────────

SOCKET_PATH     = "/tmp/servo.sock"
GRABBER_CAMERA_ID = 0   # sprawdź: v4l2-ctl --list-devices

users = {
    "admin": generate_password_hash("admin123"),
}

@auth.verify_password
def verify_password(username, password):
    if username in users and check_password_hash(users.get(username), password):
        return username
    return None

# ─────────────────────────────────────────────
#  Komunikacja z servo_daemon
# ─────────────────────────────────────────────
def send_command(cmd: str) -> str:
    """
    Wysyła komendę do servo_daemon przez Unix socket.
    Zwraca odpowiedź daemona lub 'err:...' przy problemie z połączeniem.
    """
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.settimeout(1.0)
            s.connect(SOCKET_PATH)
            s.sendall(cmd.encode())
            return s.recv(128).decode().strip()
    except FileNotFoundError:
        return "err:daemon_not_running"
    except socket.timeout:
        return "err:timeout"
    except Exception as e:
        return f"err:{e}"

# ─────────────────────────────────────────────
#  Inicjalizacja kamer
# ─────────────────────────────────────────────
csi_available = False
usb_available = False

# Kamera CSI
print("[INIT] Inicjalizacja kamery CSI...")
try:
    picam = Picamera2()
    config = picam.create_video_configuration(main={"size": (640, 480)})
    picam.configure(config)

    class StreamingOutput(io.BufferedIOBase):
        def __init__(self):
            self.frame = None
            self.condition = threading.Condition()

        def write(self, buf):
            with self.condition:
                self.frame = buf
                self.condition.notify_all()

    output_csi = StreamingOutput()
    picam.start_recording(JpegEncoder(), FileOutput(output_csi))
    csi_available = True
    print("[OK] Kamera CSI gotowa")
except Exception as e:
    print(f"[WARNING] Kamera CSI niedostępna: {e}")
    picam = None
    output_csi = None

# Kamera USB (termowizyjna)
print(f"[INIT] Inicjalizacja kamery USB (grabber ID: {GRABBER_CAMERA_ID})...")
try:
    cap_usb = cv2.VideoCapture(GRABBER_CAMERA_ID)
    if cap_usb.isOpened():
        cap_usb.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
        cap_usb.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
        usb_available = True
        print("[OK] Kamera USB gotowa")
    else:
        print("[WARNING] Kamera USB niedostępna")
        cap_usb = None
except Exception as e:
    print(f"[WARNING] Kamera USB niedostępna: {e}")
    cap_usb = None


def preprocess_thermal_frame(frame: np.ndarray) -> np.ndarray:
    """
    Replicates option-B dataset conversion:
    BGR input -> grayscale -> INFERNO colormap (BGR output, 3ch).
    """
    if frame.ndim == 3 and frame.shape[2] == 3:
        gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
    elif frame.ndim == 2:
        gray = frame
    else:
        raise ValueError(f"Unexpected frame shape: {frame.shape}")

    colored = cv2.applyColorMap(gray, cv2.COLORMAP_INFERNO)
    return colored

# ─────────────────────────────────────────────
#  Generatory strumieni
# ─────────────────────────────────────────────
def generate_csi():
    if not csi_available or output_csi is None:
        while True:
            frame = np.zeros((480, 640, 3), dtype=np.uint8)
            cv2.putText(frame, "Kamera niedostepna", (150, 240),
                        cv2.FONT_HERSHEY_SIMPLEX, 1, (255, 255, 255), 2)
            _, buffer = cv2.imencode('.jpg', frame, [cv2.IMWRITE_JPEG_QUALITY, 85])
            yield (b'--frame\r\n'
                   b'Content-Type: image/jpeg\r\n\r\n' + buffer.tobytes() + b'\r\n')
            time.sleep(1)
    while True:
        with output_csi.condition:
            output_csi.condition.wait()
            frame = output_csi.frame
        yield (b'--frame\r\n'
               b'Content-Type: image/jpeg\r\n\r\n' + frame + b'\r\n')

def generate_usb():
    model = YOLO("models/thermal_human_detector_yolo26s.onnx")

    offline_frame = np.zeros((480, 640, 3), dtype=np.uint8)
    cv2.putText(offline_frame, "Kamera niedostepna", (150, 240),
                cv2.FONT_HERSHEY_SIMPLEX, 1, (255, 255, 255), 2)

    if usb_available and cap_usb is not None:
        ret, f = cap_usb.read()
        if ret and f is not None:
            offline_frame = preprocess_thermal_frame(f)

    while True:
        if usb_available and cap_usb is not None:
            ret, frame = cap_usb.read()
            if ret and frame is not None:
                frame = preprocess_thermal_frame(frame)  # ← replicate dataset B
                results = model(frame)
                frame = results[0].plot()
            else:
                frame = offline_frame.copy()
        else:
            frame = offline_frame.copy()

        _, buffer = cv2.imencode('.jpg', frame, [cv2.IMWRITE_JPEG_QUALITY, 85])
        yield (b'--frame\r\n'
               b'Content-Type: image/jpeg\r\n\r\n' + buffer.tobytes() + b'\r\n')
        time.sleep(0.03)

# ─────────────────────────────────────────────
#  Routing — kamery
# ─────────────────────────────────────────────
@app.route('/')
@auth.login_required
def index():
    return render_template('index.html')

@app.route('/video_feed/digital')
@auth.login_required
def video_feed_digital():
    return Response(generate_csi(),
                    mimetype='multipart/x-mixed-replace; boundary=frame')

@app.route('/video_feed/thermal')
@auth.login_required
def video_feed_thermal():
    return Response(generate_usb(),
                    mimetype='multipart/x-mixed-replace; boundary=frame')

# ─────────────────────────────────────────────
#  Routing — serwa
# ─────────────────────────────────────────────
VALID_DIRS = {'w', 'a', 's', 'd'}

@app.route('/servo/start', methods=['POST'])
@auth.login_required
def servo_start():
    """
    Rozpoczyna ciągły ruch serwa w podanym kierunku.
    Body: { "dir": "w" | "a" | "s" | "d" }
    Wywołaj przy mousedown / touchstart.
    """
    data = request.get_json(silent=True) or {}
    direction = data.get('dir', '')

    if direction not in VALID_DIRS:
        return jsonify({'status': 'error', 'message': 'Nieprawidłowy kierunek'}), 400

    result = send_command(f'start:{direction}')
    ok = result == 'ok'
    return jsonify({'status': 'ok' if ok else 'error', 'message': result}), 200 if ok else 503

@app.route('/servo/stop', methods=['POST'])
@auth.login_required
def servo_stop():
    """
    Zatrzymuje ruch serwa.
    Wywołaj przy mouseup / mouseleave / touchend.
    """
    result = send_command('stop')
    ok = result == 'ok'
    return jsonify({'status': 'ok' if ok else 'error', 'message': result}), 200 if ok else 503

@app.route('/servo/center', methods=['POST'])
@auth.login_required
def servo_center():
    """Ustawia serwa w pozycji 0,0."""
    result = send_command('center')
    ok = result == 'ok'
    return jsonify({'status': 'ok' if ok else 'error', 'message': result}), 200 if ok else 503

@app.route('/servo/prezentacja', methods=['POST'])
@auth.login_required
def servo_prezentacja():
    """
    Uruchamia sekwencję prezentacji.
    Daemon odpali ją w tle — w tym czasie przyciski ruchu są zablokowane.
    """
    result = send_command('prezentacja')
    if result == 'ok':
        return jsonify({'status': 'ok'})
    if result == 'busy':
        return jsonify({'status': 'busy', 'message': 'Prezentacja już trwa'}), 409
    return jsonify({'status': 'error', 'message': result}), 503

@app.route('/servo/status', methods=['GET'])
@auth.login_required
def servo_status():
    """
    Zwraca aktualną pozycję serw i stan daemona.
    Odpowiedź daemona: "x:12.5 y:-5.0 busy:0"
    """
    result = send_command('status')
    if result.startswith('err:'):
        return jsonify({'status': 'error', 'message': result}), 503

    # Parsowanie odpowiedzi "x:12.5 y:-5.0 busy:0"
    try:
        parts = dict(p.split(':') for p in result.split())
        return jsonify({
            'status': 'ok',
            'x':    float(parts['x']),
            'y':    float(parts['y']),
            'busy': parts['busy'] == '1',
        })
    except Exception:
        return jsonify({'status': 'error', 'message': f'Zły format odpowiedzi: {result}'}), 500

@app.route('/servo/config', methods=['POST'])
@auth.login_required
def servo_config():
    """
    Ustawia parametry serwa.
    Body: { "step": float, "speed": int }
    """
    data = request.get_json(silent=True) or {}
    step = data.get('step')
    speed = data.get('speed')

    results = []
    if step is not None:
        results.append(f'set_step:{step}')
    if speed is not None:
        results.append(f'set_speed:{speed}')

    for cmd in results:
        result = send_command(cmd)
        if not result.startswith('ok'):
            return jsonify({'status': 'error', 'message': result}), 503

    return jsonify({'status': 'ok'})

# ─────────────────────────────────────────────
#  Main
# ─────────────────────────────────────────────
if __name__ == '__main__':
    try:
        print("\n" + "=" * 50)
        print("System kamer uruchomiony")
        print("URL:   http://172.20.10.11:5000")
        print("Login: admin | Hasło: admin123")
        print("Serwa: servo_daemon przez", SOCKET_PATH)
        print("=" * 50 + "\n")

        app.run(host='0.0.0.0', port=5000, debug=False, threaded=True)

    except KeyboardInterrupt:
        print("\nZatrzymano")
    finally:
        if picam is not None:
            picam.stop_recording()
            picam.close()
        if cap_usb is not None:
            cap_usb.release()