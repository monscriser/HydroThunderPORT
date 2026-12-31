// amd_cost <vertex.spv> <pixel.spv> [more pixel.spv ...]: what Mesa's compiler for AMD makes of a pixel shader, for the chip of
// the ROG Ally, with no AMD card in the computer. RADV_FORCE_FAMILY=phoenix VK_ICD_FILENAMES=.../radeon_icd.json
// gcc amd_cost.c -o amd_cost -lvulkan
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#define CHECK(x) do { VkResult r_ = (x); if (r_) { fprintf(stderr, "%s: %d\n", #x, r_); exit(1); } } while (0)
static VkDevice dev;
static uint32_t* words(const char* path, size_t* size) {
  FILE* f = fopen(path, "rb"); if (!f) { perror(path); exit(1); }
  fseek(f, 0, SEEK_END); *size = (size_t)ftell(f); rewind(f);
  uint32_t* p = malloc(*size); if (fread(p, 1, *size, f) != *size) exit(1); fclose(f); return p;
}
static VkShaderModule module(const uint32_t* p, size_t size) {
  VkShaderModuleCreateInfo i = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, size, p};
  VkShaderModule m; CHECK(vkCreateShaderModule(dev, &i, 0, &m)); return m;
}
// The bindings a module uses, by reading its words: enough for shaders of ours and of the renderer.
struct Var { uint32_t type, set, binding, storage; int has; };
static void bindings(const uint32_t* w, size_t size, VkDescriptorSetLayoutBinding out[8][64], uint32_t count[8]) {
  uint32_t bound = w[3]; struct Var* v = calloc(bound, sizeof *v);
  uint32_t* op = calloc(bound, 4), *arg = calloc(bound, 4), *len = calloc(bound, 4), *val = calloc(bound, 4), *smp = calloc(bound, 4), *buf = calloc(bound, 4);
  for (size_t i = 5; i < size / 4;) {
    uint32_t n = w[i] >> 16, o = w[i] & 0xffff; const uint32_t* a = w + i + 1;
    if (o == 71 && a[1] == 34) { v[a[0]].set = a[2]; v[a[0]].has = 1; }
    if (o == 71 && a[1] == 33) { v[a[0]].binding = a[2]; v[a[0]].has = 1; }
    if (o == 71 && a[1] == 3) buf[a[0]] = 1;  // BufferBlock
    if (o == 43) val[a[1]] = a[2];
    if (o == 59) { v[a[1]].type = a[0]; v[a[1]].storage = a[2]; }
    if (o == 25) { op[a[0]] = 25; smp[a[0]] = a[6]; arg[a[0]] = a[2]; }
    if (o == 26 || o == 27 || o == 30) { op[a[0]] = o; arg[a[0]] = a[1]; }
    if (o == 28) { op[a[0]] = 28; arg[a[0]] = a[1]; len[a[0]] = val[a[2]]; }
    if (o == 32) { op[a[0]] = 32; arg[a[0]] = a[2]; }
    i += n;
  }
  for (uint32_t k = 0; k < bound; ++k) if (v[k].has && v[k].type) {
    uint32_t t = arg[v[k].type], many = 1;
    if (op[t] == 28) { many = len[t]; t = arg[t]; }
    VkDescriptorType d = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    if (op[t] == 27) d = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    else if (op[t] == 26) d = VK_DESCRIPTOR_TYPE_SAMPLER;
    else if (op[t] == 25) d = arg[t] == 5 ? (smp[t] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER) : smp[t] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    else if (v[k].storage == 12 || buf[t]) d = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    uint32_t s = v[k].set; int seen = 0;
    if (s > 7) continue;
    for (uint32_t i = 0; i < count[s]; ++i) seen |= out[s][i].binding == v[k].binding;
    if (!seen) out[s][count[s]++] = (VkDescriptorSetLayoutBinding){v[k].binding, d, many ? many : 1, VK_SHADER_STAGE_ALL_GRAPHICS, 0};
  }
}
int main(int argc, char** argv) {
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, 0, 0, 0, 0, VK_API_VERSION_1_3};
  VkInstanceCreateInfo ii = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &app};
  VkInstance inst; CHECK(vkCreateInstance(&ii, 0, &inst));
  uint32_t n = 1; VkPhysicalDevice pd; VkResult r = vkEnumeratePhysicalDevices(inst, &n, &pd);
  if (n < 1 || r < 0) { fprintf(stderr, "no device\n"); return 1; }
  VkPhysicalDeviceProperties props; vkGetPhysicalDeviceProperties(pd, &props); printf("# %s\n", props.deviceName);
  float one = 1; VkDeviceQueueCreateInfo q = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, 0, 1, &one};
  VkPhysicalDevicePipelineExecutablePropertiesFeaturesKHR ex = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_EXECUTABLE_PROPERTIES_FEATURES_KHR, 0, 1};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &ex};
  VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
  VkPhysicalDeviceVulkan11Features f11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &f12};
  VkPhysicalDeviceFeatures2 f = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f11};
  vkGetPhysicalDeviceFeatures2(pd, &f);
  const char* ext[] = {"VK_KHR_pipeline_executable_properties"};
  VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f, 0, 1, &q, 0, 0, 1, ext};
  CHECK(vkCreateDevice(pd, &di, 0, &dev));
  PFN_vkGetPipelineExecutablePropertiesKHR props_of = (void*)vkGetDeviceProcAddr(dev, "vkGetPipelineExecutablePropertiesKHR");
  PFN_vkGetPipelineExecutableStatisticsKHR stats_of = (void*)vkGetDeviceProcAddr(dev, "vkGetPipelineExecutableStatisticsKHR");
  size_t vsize; uint32_t* vw = words(argv[1], &vsize); VkShaderModule vm = module(vw, vsize);
  for (int a = 2; a < argc; ++a) {
    size_t size; uint32_t* w = words(argv[a], &size);
    static VkDescriptorSetLayoutBinding b[8][64]; uint32_t c[8] = {0};
    bindings(w, size, b, c); bindings(vw, vsize, b, c);
    VkDescriptorSetLayout sets[8]; uint32_t ns = 0;
    for (uint32_t s = 0; s < 8; ++s) if (c[s]) ns = s + 1;
    for (uint32_t s = 0; s < ns; ++s) { VkDescriptorSetLayoutCreateInfo l = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, 0, c[s], b[s]}; CHECK(vkCreateDescriptorSetLayout(dev, &l, 0, &sets[s])); }
    VkPushConstantRange push = {VK_SHADER_STAGE_ALL_GRAPHICS, 0, 128};
    VkPipelineLayoutCreateInfo pl = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, 0, ns, sets, 1, &push}; VkPipelineLayout layout; CHECK(vkCreatePipelineLayout(dev, &pl, 0, &layout));
    VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_VERTEX_BIT, vm, "main"},
                                             {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_FRAGMENT_BIT, module(w, size), "main"}};
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, 0, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, 0, 0, 1, 0, 1, 0};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, 0, 0, VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState at = {0}; at.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, 0, 0, 0, 0, 1, &at};
    VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, 0, 0, 2, dyn};
    VkFormat format = getenv("FORMAT") ? (VkFormat)atoi(getenv("FORMAT")) : VK_FORMAT_R8G8B8A8_UNORM;
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, 0, 0, 1, &format};
    VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR, 2, st, &vi, &ia, 0, &vp, &rs, &ms, 0, &cb, &ds, layout};
    VkPipeline p; CHECK(vkCreateGraphicsPipelines(dev, 0, 1, &gp, 0, &p));
    VkPipelineInfoKHR pi = {VK_STRUCTURE_TYPE_PIPELINE_INFO_KHR, 0, p}; uint32_t ne = 8; VkPipelineExecutablePropertiesKHR pr[8];
    for (int i = 0; i < 8; ++i) pr[i] = (VkPipelineExecutablePropertiesKHR){VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_PROPERTIES_KHR};
    CHECK(props_of(dev, &pi, &ne, pr));
    for (uint32_t e = 0; e < ne; ++e) if (pr[e].stages & VK_SHADER_STAGE_FRAGMENT_BIT) {
      VkPipelineExecutableInfoKHR ei = {VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_INFO_KHR, 0, p, e}; uint32_t nst = 64; VkPipelineExecutableStatisticKHR s[64];
      for (int i = 0; i < 64; ++i) s[i] = (VkPipelineExecutableStatisticKHR){VK_STRUCTURE_TYPE_PIPELINE_EXECUTABLE_STATISTIC_KHR};
      CHECK(stats_of(dev, &ei, &nst, s)); const char* name = strrchr(argv[a], '/'); printf("%-34s", name ? name + 1 : argv[a]);
      static const char* want[] = {"Instructions", "Inverse Throughput", "Latency", "VALU", "SALU", "VMEM", "SMEM", "Branches", "VGPRs"};
      for (int k = 0; k < 9; ++k) for (uint32_t i = 0; i < nst; ++i) if (!strcmp(s[i].name, want[k])) printf(" %s %llu", want[k], (unsigned long long)s[i].value.u64);
      printf(" subgroup %u\n", pr[e].subgroupSize);
    }
    free(w);
  }
  return 0;
}
