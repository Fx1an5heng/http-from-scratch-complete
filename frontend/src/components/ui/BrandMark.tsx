interface BrandMarkProps {
  size?: 'sm' | 'md' | 'lg';
  inverted?: boolean;
}

const SIZE_CLASSES: Record<NonNullable<BrandMarkProps['size']>, string> = {
  sm: 'h-7 w-7 rounded-lg text-xs',
  md: 'h-8 w-8 rounded-lg text-sm',
  lg: 'h-10 w-10 rounded-xl text-base',
};

export function BrandMark({ size = 'md', inverted = false }: BrandMarkProps) {
  return (
    <span
      aria-hidden="true"
      className={[
        'inline-flex shrink-0 items-center justify-center font-mono font-bold tracking-tight select-none',
        SIZE_CLASSES[size],
        inverted
          ? 'bg-emerald-300/15 text-emerald-300 ring-1 ring-emerald-300/25'
          : 'bg-accent text-accent-fg',
      ].join(' ')}
    >
      &gt;_
    </span>
  );
}
