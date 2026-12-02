package com.example.greenhouse.config;

import org.eclipse.paho.client.mqttv3.MqttClient;
import org.eclipse.paho.client.mqttv3.persist.MemoryPersistence;
import org.springframework.context.annotation.Bean;
import org.springframework.context.annotation.Configuration;

@Configuration
public class MqttConfig {

    @Bean
    public MqttClient mqttClient() throws Exception {
        String broker = "tcp://broker.emqx.io:1883";
        String clientId = MqttClient.generateClientId();
        MqttClient client = new MqttClient(broker, clientId, new MemoryPersistence());
        client.connect();
        return client;
    }
}