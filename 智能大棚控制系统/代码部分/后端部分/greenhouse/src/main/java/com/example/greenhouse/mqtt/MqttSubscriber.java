package com.example.greenhouse.mqtt;

import com.example.greenhouse.entity.SensorData;
import com.example.greenhouse.repository.SensorDataRepository;
import com.fasterxml.jackson.databind.ObjectMapper;
import jakarta.annotation.PostConstruct;
import org.eclipse.paho.client.mqttv3.MqttClient;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.stereotype.Component;

@Component
public class MqttSubscriber {

    @Autowired
    private MqttClient mqttClient;

    @Autowired
    private SensorDataRepository repository;

    private final ObjectMapper objectMapper = new ObjectMapper();

    @PostConstruct
    public void subscribe() throws Exception {
        mqttClient.subscribe("greenhouse/+/data", (topic, msg) -> {
            String payload = new String(msg.getPayload());
            System.out.println("MQTT 收到：" + payload);
            try {
                SensorData data = objectMapper.readValue(payload, SensorData.class);
                repository.save(data);
            } catch (Exception e) {
                System.err.println("解析失败：" + payload + " 错误：" + e.getMessage());
            }
        });
    }
}