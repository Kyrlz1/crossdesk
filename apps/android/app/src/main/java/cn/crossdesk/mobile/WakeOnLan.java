package cn.crossdesk.mobile;

import android.os.Handler;
import android.os.Looper;
import java.io.IOException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

/** Sends Wake-on-LAN UDP magic packets on the local network. */
final class WakeOnLan {
    static final int DEFAULT_PORT = 9;
    static final int BURST_COUNT = 3;
    static final long BURST_INTERVAL_MS = 50L;

    interface Callback {
        void onComplete(Result result);
    }

    static final class Result {
        final boolean success;
        final String mac;
        final String error;

        Result(boolean success, String mac, String error) {
            this.success = success;
            this.mac = mac;
            this.error = error == null ? "" : error;
        }
    }

    private WakeOnLan() {}

    static String normalizeMac(String raw) {
        if (raw == null) return "";
        StringBuilder hex = new StringBuilder(12);
        for (int i = 0; i < raw.length(); i++) {
            char c = raw.charAt(i);
            if (c == ':' || c == '-' || c == ' ' || c == '.') continue;
            if (c >= '0' && c <= '9') {
                hex.append(c);
            } else if (c >= 'a' && c <= 'f') {
                hex.append((char) (c - 'a' + 'A'));
            } else if (c >= 'A' && c <= 'F') {
                hex.append(c);
            } else {
                return "";
            }
            if (hex.length() > 12) return "";
        }
        if (hex.length() != 12) return "";
        boolean allZero = true;
        boolean allFf = true;
        for (int i = 0; i < 12; i++) {
            char c = hex.charAt(i);
            if (c != '0') allZero = false;
            if (c != 'F') allFf = false;
        }
        if (allZero || allFf) return "";
        StringBuilder formatted = new StringBuilder(17);
        for (int i = 0; i < 6; i++) {
            if (i > 0) formatted.append(':');
            formatted.append(hex.charAt(i * 2)).append(hex.charAt(i * 2 + 1));
        }
        return formatted.toString();
    }

    static int parsePort(String raw) {
        if (raw == null || raw.trim().isEmpty()) return DEFAULT_PORT;
        try {
            int port = Integer.parseInt(raw.trim());
            return (port >= 1 && port <= 65535) ? port : -1;
        } catch (NumberFormatException ignored) {
            return -1;
        }
    }

    static byte[] buildMagicPacket(String mac) {
        String normalized = normalizeMac(mac);
        if (normalized.isEmpty()) {
            throw new IllegalArgumentException("Invalid MAC address");
        }
        byte[] macBytes = new byte[6];
        for (int i = 0; i < 6; i++) {
            int offset = i * 3;
            macBytes[i] = (byte) Integer.parseInt(normalized.substring(offset, offset + 2), 16);
        }
        byte[] packet = new byte[6 + 16 * 6];
        for (int i = 0; i < 6; i++) {
            packet[i] = (byte) 0xFF;
        }
        for (int i = 6; i < packet.length; i += 6) {
            System.arraycopy(macBytes, 0, packet, i, 6);
        }
        return packet;
    }

    static List<InetAddress> resolveBroadcastTargets(String customBroadcast) throws IOException {
        Set<InetAddress> targets = new LinkedHashSet<>();
        String trimmed = customBroadcast == null ? "" : customBroadcast.trim();
        if (!trimmed.isEmpty()) {
            targets.add(InetAddress.getByName(trimmed));
            return new ArrayList<>(targets);
        }
        try {
            Enumeration<NetworkInterface> interfaces = NetworkInterface.getNetworkInterfaces();
            while (interfaces != null && interfaces.hasMoreElements()) {
                NetworkInterface nif = interfaces.nextElement();
                if (!nif.isUp() || nif.isLoopback() || nif.isPointToPoint()) continue;
                for (InterfaceAddress addr : nif.getInterfaceAddresses()) {
                    InetAddress broadcast = addr.getBroadcast();
                    if (broadcast instanceof Inet4Address) {
                        targets.add(broadcast);
                    }
                }
            }
        } catch (Exception ignored) {
            // Fall through to limited broadcast 255.255.255.255.
        }
        targets.add(InetAddress.getByName("255.255.255.255"));
        return new ArrayList<>(targets);
    }

    static Result send(String mac, String customBroadcast, int port) {
        String normalized = normalizeMac(mac);
        if (normalized.isEmpty()) {
            return new Result(false, "", "Invalid MAC address");
        }
        int targetPort = (port >= 1 && port <= 65535) ? port : DEFAULT_PORT;
        byte[] payload = buildMagicPacket(normalized);
        List<InetAddress> targets;
        try {
            targets = resolveBroadcastTargets(customBroadcast);
        } catch (IOException error) {
            return new Result(false, normalized, error.getMessage());
        }
        if (targets.isEmpty()) {
            return new Result(false, normalized, "No broadcast target");
        }

        boolean anySent = false;
        String lastError = "";
        try (DatagramSocket socket = new DatagramSocket()) {
            socket.setBroadcast(true);
            for (int attempt = 0; attempt < BURST_COUNT; attempt++) {
                for (InetAddress target : targets) {
                    try {
                        DatagramPacket packet = new DatagramPacket(payload, payload.length, target, targetPort);
                        socket.send(packet);
                        anySent = true;
                    } catch (IOException error) {
                        lastError = error.getMessage() == null ? error.toString() : error.getMessage();
                    }
                }
                if (attempt + 1 < BURST_COUNT) {
                    try {
                        Thread.sleep(BURST_INTERVAL_MS);
                    } catch (InterruptedException ignored) {
                        Thread.currentThread().interrupt();
                        break;
                    }
                }
            }
        } catch (IOException error) {
            lastError = error.getMessage() == null ? error.toString() : error.getMessage();
        }
        return new Result(anySent, normalized, anySent ? "" : lastError);
    }

    static void sendAsync(String mac, String customBroadcast, int port, Callback callback) {
        Handler main = new Handler(Looper.getMainLooper());
        new Thread(() -> {
            Result result = send(mac, customBroadcast, port);
            if (callback != null) {
                main.post(() -> callback.onComplete(result));
            }
        }, "crossdesk-wol").start();
    }
}
