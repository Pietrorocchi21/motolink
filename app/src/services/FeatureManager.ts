export class FeatureManager {
  async isActive(featureId: string): Promise<boolean> { return false; }
  async activate(featureId: string): Promise<void> {}
  async deactivate(featureId: string): Promise<void> {}
}
