# EndoForge

**第十一阶段 Game04 · 腔镜胆囊双钳仿真**

EndoForge 由 Avalon（[avalon-lune](https://github.com/avalon-lune)）开发和维护。操作者在 Unreal Engine 中控制两把钳，夹住、牵拉和释放同一个胆囊。独立的 C++ 物理程序计算胆囊壁、肝床附着和钳口接触，并将已接受的组织形状与每把钳的反力传回画面。

当前公开的是 **2026 年 11 月 18 日封存的 Game04**。同一场景可以运行纯 FEM、纯 XPBD 或混合 HYBRID。混合模式先用 XPBD 求器械接触下的形变，再用共旋 FEM 校正材料与接触的平衡。

[中文技术说明与三法对照](docs/PHASE11.zh-CN.md) · [启动与构建说明（English）](Phase11/README.md) · [第 1–11 阶段历史](docs/MILESTONES.md) · [文档目录](docs/README.md)

![Game04 实窗中两把器械夹持并牵拉胆囊](docs/images/phase11/game04-dual-traction.png)

两把钳保持抓持，右钳和左钳先后沿同一方向各移动约 2 mm。[全景、单钳接触、双钳牵拉、回放末帧与原图来源](docs/images/phase11/README.md)

## Game04 的实测结果

在相同的胆囊和实际器械轨迹上比较三个后端。节点 RMS 为加载段 724 个物理节点相对独立数值参考的三维位置误差。原生步 P95 为三轮加载测量各自 P95 的中位数。

| 工况 | 后端 | 物理步 P95（ms） | 节点 RMS（mm） | 左钳力 RMS（mN） | 右钳力 RMS（mN） |
|---|---|---:|---:|---:|---:|
| 单钳 | FEM | 20.389 | 0.143607 | 0.83328 | — |
| 单钳 | XPBD | **4.119** | 0.012295 | 0.44776 | — |
| 单钳 | HYBRID | 6.927 | **0.003746** | **0.08704** | — |
| 双钳 | FEM | 22.705 | 0.192920 | 1.88805 | 7.07891 |
| 双钳 | XPBD | 14.329 | 0.085813 | 0.83671 | 1.56714 |
| 双钳 | HYBRID | **9.532** | **0.007889** | **0.15298** | **0.21686** |

**双钳**工况下，HYBRID 相对纯 XPBD 的物理步 P95 降低约 33.5%，节点和两把钳的力误差也更小。**单钳**工况下，纯 XPBD 最快。将数值参考从每帧至少一个子步细化到至少四个子步，混合算法相对 XPBD 的单钳形变改善从 69.53% 降至 **12.68%**，低于 20% 目标。材料与反力尚缺真实组织实验标定。[原始精度与计时表](docs/verification/phase11/native-comparison.csv) · [参考细化结果](docs/verification/phase11/time-refinement.csv)

原发布实窗中，HYBRID 从输入到主窗口像素读回的 P95 为单钳 **105.38 ms**、双钳 **117.95 ms**。这个口径包含显示链路中的软件工作，与表内的物理步耗时分别测量。[实窗数据](docs/verification/phase11/ue-window.csv)

## 运行与源码

拿到 Game04 Win64 运行包后，完整解压并双击 `StartTrainer.cmd`。启动菜单按 **F** 选 FEM、**X** 选 XPBD、**H** 选 HYBRID，按 **F10** 结束会话后可切换。GitHub 提供源码、测量数据和实际截图；Win64 运行包单独分发。

| 从这里开始 | 内容 |
|---|---|
| [Game04 UE 工程](Phase11/UE/Prototype/LapTrainer/LapTrainer.uproject) | 当前可编辑项目。键鼠输入、物理通信、组织显示、录制及回放。 |
| [混合求解器](Phase11/Solver) · [纯 FEM、XPBD 对照](Phase11/Controls) | 与已发布构建对应的原生源码、参考实现和构建输入。 |
| [原始胆囊与肝模型](Assets/Phase9) | 三种模式共用的原始几何、材质和物理网格。目录名记录模型的来源阶段。 |
| [版本身份](docs/verification/phase11/identity.json) · [数据来源](docs/verification/phase11/measurement-provenance.json) | 程序、网格、发布归档和数据表的 SHA-256。 |

**English guide.** Phase 11 Game04 runs FEM, XPBD and a hybrid solver on the same gallbladder. The [source map and build guide](Phase11/README.md) identifies the UE project, native targets, dependencies and launcher. Accuracy and timing apply to the identified Game04 binaries and trajectories.

## 从第 1 阶段到 Game04

| 阶段 | 当时实际实现的内容 |
|---|---|
| 1 | 打通 UE 与原生物理进程，建立键鼠抓取、牵拉和释放操作。 |
| 2 | 用有厚度的四面体组织垫验证双钳瓣摩擦抓持。 |
| 3 | 加入抓钳与剪刀协同、薄膜切割和切后形变。 |
| 4 | 在平面与曲面试件上完成录制、回放和状态捕获，修正曲面撤回时的碰撞问题。 |
| 5 | 建立原创胆囊、静态肝和局部腹腔，加入肝床附着及双钳牵拉。 |
| 6 | 改进观察与操作、显示网格、渲染和持续抓持，形成可核对的图像与物理状态。 |
| 7 | 改进肝表面、材质和附着区显示，核验原生运行及解压后的程序。 |
| 8 | 完善局部外观和解剖标志，保留双目图像与状态对应检查。 |
| 9 | 改进胆囊轮廓与加权附着，输出节点速度和带方向的钳口反力；后续迭代分别处理稳定性、反馈恢复、FEM 性能和自由操作。 |
| 10 | 在同一胆囊场景中交付可切换的纯 FEM 与纯 XPBD 双模式。 |
| **11 · Game04** | **加入 XPBD 预测与 FEM 校正的混合模式，记录逐钳整帧反力，完成三法数值对照与真实 UE 窗口测量。** |

[逐阶段实现、评审范围与历史证据](docs/MILESTONES.md) · [第九阶段当时的完整首页](https://github.com/avalon-lune/EndoForge/blob/f91077bbc0e4795497354518a285a0bafd684c57/README.md) · [研究方向与范围](docs/BRANCH-BOUNDARY.md) · [第三方来源](docs/THIRD_PARTY.md)
