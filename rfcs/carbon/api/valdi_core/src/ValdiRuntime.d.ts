export interface AnchorActivation {
  readonly href: string;
  readonly target?: '_self' | '_blank';
  readonly rel?: string;
}
export type AnchorActivationHandler = (link: AnchorActivation) => void;
