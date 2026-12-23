package com.gutoc7.myampsim.remote;

import java.io.IOException;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.net.SocketTimeoutException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Enumeration;
import java.util.List;

/**
 * Finds the computers on this network that have phone control turned on.
 * It asks everyone on the network, and My Amp Sim answers with the name of the computer.
 */
final class ComputerFinder extends Thread {
    /** Called on the finder's own thread, every time a computer answers. */
    interface Listener {
        void onFound(String address, String name);
    }

    // The same as in RemoteServer.h
    static final int FIRST_PORT = 51800;
    private static final int NUM_PORTS = 4;
    private static final String QUESTION = "MyAmpSim?";
    private static final String ANSWER = "MyAmpSim!";

    private final Listener listener;
    private volatile boolean stopped;

    ComputerFinder(Listener listener) {
        super("ComputerFinder");
        this.listener = listener;
        setDaemon(true);
    }

    void finish() {
        stopped = true;
        interrupt();
    }

    @Override
    public void run() {
        while (!stopped) {
            try (DatagramSocket socket = new DatagramSocket()) {
                socket.setBroadcast(true);
                socket.setSoTimeout(1000);
                while (!stopped) {
                    ask(socket);
                    listen(socket);
                }
            } catch (IOException e) {
                pause(); // No network yet
            }
        }
    }

    private static void ask(DatagramSocket socket) throws IOException {
        byte[] question = QUESTION.getBytes(StandardCharsets.UTF_8);
        for (InetAddress everyone : broadcastAddresses()) {
            for (int port = FIRST_PORT; port < FIRST_PORT + NUM_PORTS; ++port) {
                try {
                    socket.send(new DatagramPacket(question, question.length, everyone, port));
                } catch (IOException e) {
                    break; // This connection can't reach a network. Another one may.
                }
            }
        }
    }

    /** Collects answers until none has come for a second. */
    private void listen(DatagramSocket socket) throws IOException {
        byte[] buffer = new byte[256];
        long end = System.nanoTime() + 2_000_000_000L;
        while (!stopped && System.nanoTime() < end) {
            DatagramPacket packet = new DatagramPacket(buffer, buffer.length);
            try {
                socket.receive(packet);
            } catch (SocketTimeoutException e) {
                return;
            }
            String text = new String(packet.getData(), 0, packet.getLength(), StandardCharsets.UTF_8);
            if (text.startsWith(ANSWER)) {
                listener.onFound(packet.getAddress().getHostAddress() + ":" + packet.getPort(), text.substring(ANSWER.length()));
            }
        }
    }

    private static List<InetAddress> broadcastAddresses() throws IOException {
        List<InetAddress> addresses = new ArrayList<>();
        Enumeration<NetworkInterface> networks = NetworkInterface.getNetworkInterfaces();
        if (networks == null) return addresses; // Aeroplane mode, on some versions of Android
        for (NetworkInterface network : Collections.list(networks)) {
            if (!network.isUp() || network.isLoopback()) continue;
            for (InterfaceAddress address : network.getInterfaceAddresses()) {
                if (address.getBroadcast() != null) addresses.add(address.getBroadcast());
            }
        }
        return addresses;
    }

    private void pause() {
        try {
            Thread.sleep(1000);
        } catch (InterruptedException e) {
            // Only finish() does this
        }
    }
}
