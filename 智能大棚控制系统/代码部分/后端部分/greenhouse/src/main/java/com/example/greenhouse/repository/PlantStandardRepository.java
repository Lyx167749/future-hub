package com.example.greenhouse.repository;

import com.example.greenhouse.entity.PlantStandard;
import org.springframework.data.jpa.repository.JpaRepository;

import java.util.List;

public interface PlantStandardRepository extends JpaRepository<PlantStandard, Long> {

    // 按名称模糊查询，比如输入"番茄"能查到
    List<PlantStandard> findByNameContaining(String name);

    // 按类别查询，比如输入"叶菜类"
    List<PlantStandard> findByCategory(String category);

    // 名称或类别模糊匹配，最通用
    List<PlantStandard> findByNameContainingOrCategoryContaining(String name, String category);
}