package com.example.greenhouse.entity;

import jakarta.persistence.*;
import lombok.Data;
import com.fasterxml.jackson.annotation.JsonIgnoreProperties;

@Data
@Entity
@Table(name = "sensor_data")
@JsonIgnoreProperties(ignoreUnknown = true)
public class SensorData {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    private String deviceId;
    private Double temp;
    private Double humi;
    private Double co2;

    // 新增字段
    private Double ph;
    private Double lux;
    private Double wind;

    // 数据发生时间，由设备发来
    private String dataTime;
}