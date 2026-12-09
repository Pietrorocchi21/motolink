export class FeatureManager {
  async isActive(_featureId: string): Promise<boolean> {
    return false;
  }
  async activate(_featureId: string): Promise<void> {}
  async deactivate(_featureId: string): Promise<void> {}
}
