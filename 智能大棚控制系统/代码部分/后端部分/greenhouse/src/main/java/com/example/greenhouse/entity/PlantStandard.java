package com.example.greenhouse.entity;

import jakarta.persistence.*;
import lombok.Data;

@Data
@Entity
@Table(name = "plant_standard")
public class PlantStandard {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    // 植物名称，比如 "番茄"
    private String name;

    // 类别，比如 "茄果类"、"叶菜类"
    private String category;

    // 温度范围
    private Double tempMin;
    private Double tempMax;

    // 湿度范围
    private Double humiMin;
    private Double humiMax;

    // 光照范围
    private Double luxMin;
    private Double luxMax;

    // pH 范围
    private Double phMin;
    private Double phMax;

    // CO2 范围（可选）
    private Double co2Min;
    private Double co2Max;

    // 备注，比如 "喜温、需充足光照"
    private String remark;
}