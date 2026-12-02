package com.example.greenhouse.controller;

import com.example.greenhouse.entity.SensorData;
import com.example.greenhouse.repository.SensorDataRepository;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.web.bind.annotation.*;
import java.util.HashMap;
import java.util.Map;
import java.util.List;

@RestController
@RequestMapping("/api")
public class DataController {

    @Autowired
    private SensorDataRepository repository;

    @PostMapping("/data")
    public SensorData receive(@RequestBody SensorData data) {
        System.out.println("收到数据：" + data);
        return repository.save(data);
    }

    @GetMapping("/data/latest")
    public SensorData latest(@RequestParam String deviceId) {
        return repository.findTopByDeviceIdOrderByIdDesc(deviceId);
    }

    @GetMapping("/data/all")
    public List<SensorData> all() {
        return repository.findAll();
    }
    @DeleteMapping("/data/all")
    public Map<String, Object> deleteAll() {
        long count = repository.count();
        repository.deleteAll();
        Map<String, Object> result = new HashMap<>();
        result.put("code", 0);
        result.put("msg", "已清空 " + count + " 条数据");
        return result;
    }
}