package com.example.greenhouse.repository;

import com.example.greenhouse.entity.SensorData;
import org.springframework.data.jpa.repository.JpaRepository;

public interface SensorDataRepository extends JpaRepository<SensorData, Long> {
    SensorData findTopByDeviceIdOrderByIdDesc(String deviceId);
}